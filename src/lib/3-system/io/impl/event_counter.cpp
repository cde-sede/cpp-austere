#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/impl/native_descriptor.hpp"
#include "3-system/file/impl/native_object.hpp"
#include "3-system/io/epoll_events.hpp"
#include "3-system/io/impl/event_counter.hpp"
#include "3-system/memory/free.hpp"
#include "3-system/memory/mallocarray.hpp"
#include "3-system/sync/mutex.hpp"

#if ca_platform(windows)

#include "3-system/error/impl/windows_error.hpp"

#include <windows.h>

namespace ca {


	namespace sys {


		namespace impl {

			/* @DOC _readable is set while the count is not 0, _writable while it has room. */
			struct event_counter final {
					using self = ca::sys::impl::event_counter;
					ca::sys::impl::native_object _object;
					ca::mutex _lock;
					int _fd;
					ca::u64 _count;
					HANDLE _readable;
					HANDLE _writable;
			}; // struct event_counter

		} // namespace impl

	} // namespace sys

} // namespace ca

using counter = ca::sys::impl::event_counter; // ns-leak: ignore

static constexpr ca::u64 MOST = 0xFFFFFFFFFFFFFFFEU;

[[nodiscard]] static auto counter_of(ca::sys::impl::native_object& object) noexcept -> counter& {
	return reinterpret_cast<counter&>(object);
}

[[nodiscard]] static auto failed(const ca::error error) noexcept -> ca::failure<ca::error> {

	ca::sys::set_last_error(error);
	return ca::failure{error};
}

[[nodiscard]] static auto read_counter(ca::sys::impl::native_object& object, const ca::span<ca::byte> buffer) noexcept -> ca::result<ca::usz> {

	counter& c = counter_of(object);
	if (buffer.size() < sizeof(ca::u64)) [[unlikely]]
		return failed(ca::errc::invalid_argument);
	for (;;) {
		c._lock.lock();
		const ca::u64 value = ca::exchange(c._count, 0U);
		if (value != 0U) {
			::ResetEvent(c._readable);
			::SetEvent(c._writable);
		}
		c._lock.unlock();
		if (value != 0U) {
			ca::copy_bytes(buffer.data(), &value, sizeof(value));
			return ca::usz{sizeof(value)};
		}
		if (object._nonblocking.load<ca::memory_order::relaxed>()) {
			ca::sys::impl::report_change(c._fd, ca::sys::epoll_events::readable);
			return failed(ca::errc::try_again);
		}
		::WaitForSingleObject(c._readable, INFINITE);
	}
}

[[nodiscard]] static auto write_counter(ca::sys::impl::native_object& object, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	counter& c = counter_of(object);
	ca::u64 value = 0U;
	if (bytes.size() >= sizeof(value))
		ca::copy_bytes(&value, bytes.data(), sizeof(value));
	if (bytes.size() < sizeof(value) || value > MOST) [[unlikely]]
		return failed(ca::errc::invalid_argument);
	for (;;) {
		c._lock.lock();
		const bool fits = value <= MOST - c._count;
		if (fits) {
			c._count += value;
			if (c._count != 0U)
				::SetEvent(c._readable);
		}
		if (!fits || c._count == MOST)
			::ResetEvent(c._writable);
		c._lock.unlock();
		if (fits) [[likely]] {
			ca::sys::impl::report_change(c._fd, ca::sys::epoll_events::readable);
			return ca::usz{sizeof(value)};
		}
		if (object._nonblocking.load<ca::memory_order::relaxed>()) {
			ca::sys::impl::report_change(c._fd, ca::sys::epoll_events::writable);
			return failed(ca::errc::try_again);
		}
		::WaitForSingleObject(c._writable, INFINITE);
	}
}

[[nodiscard]] static auto ready_counter(ca::sys::impl::native_object& object, const ca::u32 wanted) noexcept -> ca::u32 {

	counter& c = counter_of(object);
	c._lock.lock();
	const ca::u32 ready = (c._count != 0U ? ca::sys::epoll_events::readable : 0U) | (c._count < MOST ? ca::sys::epoll_events::writable : 0U);
	c._lock.unlock();
	return ready & wanted;
}

[[nodiscard]] static auto waitable_counter(ca::sys::impl::native_object& object, const ca::u32 wanted) noexcept -> void* {

	if ((wanted & ca::sys::epoll_events::readable) != 0U)
		return counter_of(object)._readable;
	return (wanted & ca::sys::epoll_events::writable) != 0U ? counter_of(object)._writable : nullptr;
}

[[nodiscard]] static auto close_counter(ca::sys::impl::native_object& object) noexcept -> ca::result<void> {

	counter& c = counter_of(object);
	::CloseHandle(c._readable);
	::CloseHandle(c._writable);
	ca::sys::free(&c);
	return ca::result<void>{};
}

static constexpr ca::sys::impl::object_operations_table operations{&read_counter, &write_counter, &ready_counter, &waitable_counter, &close_counter};

[[nodiscard]] auto ca::sys::impl::open_event_counter(const ca::u32 initial, const bool nonblocking) noexcept -> ca::result<int> {

	const auto block = ca::sys::mallocarray(1U, sizeof(counter));
	if (!block) [[unlikely]]
		return block.propagate();
	const HANDLE readable = ::CreateEventW(nullptr, TRUE, initial != 0U ? TRUE : FALSE, nullptr);
	const HANDLE writable = readable != nullptr ? ::CreateEventW(nullptr, TRUE, TRUE, nullptr) : nullptr;
	if (writable == nullptr) [[unlikely]] {
		const ca::error error = ca::sys::impl::windows_error();
		if (readable != nullptr)
			::CloseHandle(readable);
		ca::sys::free(*block);
		return ca::failure{error};
	}
	counter& c = *ca::construct_at(static_cast<counter*>(*block));
	c._object._operations = &operations;
	c._object._nonblocking.store<ca::memory_order::relaxed>(nonblocking);
	   c._count = initial;
	c._readable = readable;
	c._writable = writable;
	const auto fd = ca::sys::impl::adopt_object(c._object);
	if (!fd) [[unlikely]] {
		static_cast<void>(close_counter(c._object));
		return fd.propagate();
	}
	c._fd = *fd;
	return *fd;
}

#endif
