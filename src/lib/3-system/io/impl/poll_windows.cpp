#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/utility/offset_of.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/impl/native_descriptor.hpp"
#include "3-system/file/impl/native_object.hpp"
#include "3-system/io/epoll_events.hpp"
#include "3-system/io/impl/afd.hpp"
#include "3-system/io/poll.hpp"
#include "3-system/io/poll_events.hpp"
#include "3-system/memory/free.hpp"
#include "3-system/memory/mallocarray.hpp"
#include "3-system/time/clock.hpp"
#include "3-system/time/now.hpp"

#if ca_platform(windows)

#include "3-system/error/impl/windows_error.hpp"
#include "3-system/file/impl/handle_of.hpp"

#include <windows.h>

namespace ca {


	namespace sys {


		namespace impl {

			/* @DOC Reaches what a poll_entry reports. */
			struct poll_layout final {
					using self = ca::sys::impl::poll_layout;
					[[nodiscard]] static auto reported(ca::sys::poll_entry& entry) noexcept -> short& {
						return entry._reported;
					}
			}; // struct poll_layout

		} // namespace impl

	} // namespace sys

} // namespace ca

namespace ev = ca::sys::epoll_events; // ns-leak: ignore

static_assert(ca::sys::poll_events::readable == ev::readable && ca::sys::poll_events::writable == ev::writable);
static_assert(ca::sys::poll_events::error == ev::error && ca::sys::poll_events::hangup == ev::hangup);

/* How often what no event announces (a pipe that is not ca's) is looked at, in milliseconds. */
static constexpr DWORD GLANCE = 10U;

/* One for the process: every request has an event of its own. */
static constinit ca::atomic<void*> shared_afd{nullptr}; // file-state: ignore

/* One call: request, of size bytes, holds its sockets and is null without any; _handles what else
   to wait for. */
struct waiting final { // ns-leak: ignore
		using self = waiting;
		void* _afd;
		ca::sys::impl::afd_request* _request;
		ca::usz _size;
		ca::usz _sockets;
		HANDLE _event;
		HANDLE _handles[MAXIMUM_WAIT_OBJECTS];
		DWORD _count;
		bool _glances;
}; // struct waiting

[[nodiscard]] static auto open_shared_afd(void) noexcept -> ca::result<void*> {

	void* known = shared_afd.load<ca::memory_order::acquire>();
	if (known != nullptr)
		return known;
	const auto opened = ca::sys::impl::afd_open();
	if (!opened || shared_afd.compare_exchange_strong(known, *opened))
		return opened;
	::CloseHandle(*opened);
	return known;
}

static auto wait_too(waiting& w, const HANDLE handle) noexcept -> void {

	if (w._count < MAXIMUM_WAIT_OBJECTS && handle != ca::sys::impl::unannounced())
		w._handles[w._count++] = handle;
	else
		w._glances = true;
}

/* A descriptor of the C runtime: files never make wait; a console says when it has input. */
[[nodiscard]] static auto ready_file(waiting& w, const int fd, const ca::u32 wanted) noexcept -> ca::u32 {

	const auto handle = ca::sys::impl::handle_of(fd);
	if (!handle)
		return static_cast<ca::u32>(ca::sys::poll_events::invalid);
	const DWORD type = ::GetFileType(*handle);
	if ((wanted & ev::readable) == 0U || (type != FILE_TYPE_PIPE && type != FILE_TYPE_CHAR))
		return wanted;
	DWORD value = 0U;
	if (type == FILE_TYPE_CHAR) {
		if (::GetConsoleMode(*handle, &value) == 0 || ::WaitForSingleObject(*handle, 0U) == WAIT_OBJECT_0)
			return wanted;
		wait_too(w, *handle);
		return wanted & ~ev::readable;
	}
	w._glances = true;
	if (::PeekNamedPipe(*handle, nullptr, 0U, nullptr, &value, nullptr) == 0)
		return (wanted & ~ev::readable) | ev::hangup;
	return value != 0U ? wanted : wanted & ~ev::readable;
}

[[nodiscard]] static auto driver_handle(const int fd) noexcept -> ca::result<ca::u64> {

	const auto* const operations = ca::sys::impl::operations_of(fd);
	return operations != nullptr ? operations->_base(fd) : ca::result<ca::u64>{ca::failure{ca::errc::bad_descriptor}};
}

/* Reports what holds of everything but the open sockets, and lists what to wait for; how many
   report. */
[[nodiscard]] static auto look(waiting& w, const ca::span<ca::sys::poll_entry> entries) noexcept -> ca::usz {

	ca::usz ready = 0U;
	  w._count = 0U;
	w._glances = false;
	if (w._sockets != 0U)
		wait_too(w, w._event);
	for (ca::sys::poll_entry& entry : entries) {
		short& reported = ca::sys::impl::poll_layout::reported(entry);
		const int fd = entry.fd();
		reported = 0;
		if (fd < 0)
			continue;
		if (ca::sys::impl::is_socket(fd)) {
			if (!driver_handle(fd)) {
				reported = ca::sys::poll_events::invalid;
				++ready;
			}
			continue;
		}
		const ca::u32 wanted = static_cast<ca::u32>(entry.events()) & (ev::readable | ev::writable);
		if (!ca::sys::impl::is_native(fd))
			reported = static_cast<short>(ready_file(w, fd, wanted));
		else {
			ca::sys::impl::native_object* const object = ca::sys::impl::object_of(fd);
			if (object == nullptr || object->_operations->_ready == nullptr)
				reported = ca::sys::poll_events::invalid;
			else {
				reported = static_cast<short>(object->_operations->_ready(*object, wanted));
				void* const handle = reported == 0 ? object->_operations->_waitable(*object, wanted) : nullptr;
				if (handle != nullptr)
					wait_too(w, handle);
			}
		}
		ready += reported != 0 ? 1U : 0U;
	}
	return ready;
}

[[nodiscard]] static auto sockets_of(waiting& w) noexcept -> ca::sys::impl::afd_socket* {
	return reinterpret_cast<ca::sys::impl::afd_socket*>(w._request + 1);
}

/* Asks about every socket. */
static auto fill(waiting& w, const ca::span<ca::sys::poll_entry> entries) noexcept -> void {

	ca::u32 count = 0U;
	for (const ca::sys::poll_entry& entry : entries) {
		const auto base = ca::sys::impl::is_socket(entry.fd()) ? driver_handle(entry.fd()) : ca::result<ca::u64>{ca::failure{ca::errc::bad_descriptor}};
		if (base)
			sockets_of(w)[count++] = ca::sys::impl::afd_socket{*base, ca::sys::impl::to_afd(static_cast<ca::u32>(entry.events())), 0};
	}
	    w._request->_count = count;
	w._request->_exclusive = 0U;
}

/* What the driver answered, to every entry of each socket it names; how many report. */
[[nodiscard]] static auto gather(waiting& w, const ca::sys::impl::afd_status& status, const ca::span<ca::sys::poll_entry> entries) noexcept -> ca::usz {

	if (status._status != 0)
		return 0U;
	ca::usz ready = 0U;
	for (ca::sys::poll_entry& entry : entries) {
		if (!ca::sys::impl::is_socket(entry.fd()) || entry.reported() != 0)
			continue;
		const auto base = driver_handle(entry.fd());
		for (ca::u32 i = 0U; base && i < w._request->_count; ++i) {
			const ca::sys::impl::afd_socket& answer = sockets_of(w)[i];
			if (answer._socket != *base)
				continue;
			const ca::u32 events = ca::sys::impl::from_afd(answer._events) & (static_cast<ca::u32>(entry.events()) | ev::error | ev::hangup);
			ca::sys::impl::poll_layout::reported(entry) = static_cast<short>(events);
			ready += events != 0U ? 1U : 0U;
			break;
		}
	}
	return ready;
}

[[nodiscard]] static auto milliseconds_until(const ca::i64 deadline) noexcept -> DWORD {

	const ca::i64 left = deadline - ca::sys::now(ca::sys::clock::monotonic);
	return left <= 0 ? 0U : static_cast<DWORD>((left + 999999) / 1000000);
}

[[nodiscard]] static auto run(waiting& w, const ca::span<ca::sys::poll_entry> entries, const ca::i32 timeout_ms) noexcept -> ca::result<ca::usz> {

	const ca::i64 deadline = timeout_ms > 0 ? ca::sys::now(ca::sys::clock::monotonic) + ca::i64{timeout_ms} * 1000000 : 0;
	for (;;) {
		ca::usz ready = look(w, entries);
		ca::sys::impl::afd_status status{};
		bool asked = false;
		if (w._sockets != 0U) {
			fill(w, entries);
			w._request->_timeout = ready != 0U || timeout_ms == 0 ? 0 : ca::sys::impl::afd_forever;
			::ResetEvent(w._event);
			asked = w._request->_count != 0U;
			if (asked && !ca::sys::impl::afd_poll(w._afd, w._event, false, status, *w._request, w._size)) [[unlikely]] {
				ca::sys::set_last_error(ca::errc::io_error);
				return ca::failure{ca::errc::io_error};
			}
		}
		const DWORD left = timeout_ms < 0 ? INFINITE : timeout_ms == 0 ? 0U : milliseconds_until(deadline);
		const DWORD wait = ready != 0U ? 0U : w._glances && left > GLANCE ? GLANCE : left;
		if (w._count != 0U)
			::WaitForMultipleObjects(w._count, w._handles, FALSE, wait);
		else if (wait != 0U)
			::Sleep(wait);
		if (asked) {
			ca::sys::impl::afd_cancel(w._afd, status);
			::WaitForSingleObject(w._event, INFINITE);
			ready = look(w, entries) + gather(w, status, entries);
		}
		else if (ready == 0U)
			ready = look(w, entries);
		if (ready != 0U || left == 0U)
			return ready;
	}
}

[[nodiscard]] auto ca::sys::poll(const ca::span<ca::sys::poll_entry> entries, const ca::i32 timeout_ms) noexcept -> ca::result<ca::usz> {

	waiting w{};
	for (const ca::sys::poll_entry& entry : entries)
		w._sockets += ca::sys::impl::is_socket(entry.fd()) ? 1U : 0U;
	if (w._sockets == 0U)
		return run(w, entries, timeout_ms);
	const auto afd = open_shared_afd();
	if (!afd) [[unlikely]]
		return afd.propagate();
	w._size = sizeof(ca::sys::impl::afd_request) + w._sockets * sizeof(ca::sys::impl::afd_socket);
	const auto block = ca::sys::mallocarray(1U, w._size);
	if (!block) [[unlikely]]
		return block.propagate();
	    w._afd = *afd;
	w._request = static_cast<ca::sys::impl::afd_request*>(*block);
	  w._event = ::CreateEventW(nullptr, TRUE, FALSE, nullptr);
	const auto ready = w._event != nullptr ? run(w, entries, timeout_ms) : ca::result<ca::usz>{ca::failure{ca::sys::impl::windows_error()}};
	if (w._event != nullptr)
		::CloseHandle(w._event);
	ca::sys::free(*block);
	return ready;
}

#endif
