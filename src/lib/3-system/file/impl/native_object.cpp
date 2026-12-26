#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/impl/native_descriptor.hpp"
#include "3-system/file/impl/native_object.hpp"

#if ca_platform(windows)

static constexpr ca::usz SLOTS = 4096U;

static constinit ca::atomic<ca::sys::impl::native_object*> slots[SLOTS]{}; // file-state: ignore
static constinit ca::atomic<ca::usz> next_slot{0U}; // file-state: ignore

[[nodiscard]] static auto failed(const ca::error error) noexcept -> ca::failure<ca::error> {

	ca::sys::set_last_error(error);
	return ca::failure{error};
}

[[nodiscard]] static auto read_object(const int fd, const ca::span<ca::byte> buffer) noexcept -> ca::result<ca::usz> {

	ca::sys::impl::native_object* const object = ca::sys::impl::object_of(fd);
	if (object == nullptr || object->_operations->_read == nullptr) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	return object->_operations->_read(*object, buffer);
}

[[nodiscard]] static auto write_object(const int fd, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	ca::sys::impl::native_object* const object = ca::sys::impl::object_of(fd);
	if (object == nullptr || object->_operations->_write == nullptr) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	return object->_operations->_write(*object, bytes);
}

[[nodiscard]] static auto close_object(const int fd) noexcept -> ca::result<void> {

	const ca::usz slot = static_cast<ca::usz>(fd & ca::sys::impl::NATIVE_MASK);
	ca::sys::impl::native_object* const object = slot < SLOTS ? slots[slot].exchange(nullptr) : nullptr;
	if (object == nullptr) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	return object->_operations->_close(*object);
}

[[nodiscard]] static auto is_nonblocking(const int fd) noexcept -> ca::result<bool> {

	const ca::sys::impl::native_object* const object = ca::sys::impl::object_of(fd);
	if (object == nullptr) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	return object->_nonblocking.load<ca::memory_order::relaxed>();
}

[[nodiscard]] static auto set_nonblocking(const int fd, const bool on) noexcept -> ca::result<void> {

	ca::sys::impl::native_object* const object = ca::sys::impl::object_of(fd);
	if (object == nullptr) [[unlikely]]
		return failed(ca::errc::bad_descriptor);
	object->_nonblocking.store<ca::memory_order::relaxed>(on);
	return ca::result<void>{};
}

static constexpr ca::sys::impl::descriptor_operations operations{&read_object, &write_object, &close_object, &is_nonblocking, &set_nonblocking, nullptr};

[[nodiscard]] auto ca::sys::impl::adopt_object(ca::sys::impl::native_object& object) noexcept -> ca::result<int> {

	ca::sys::impl::object_operations.store<ca::memory_order::release>(&operations);
	const ca::usz first = next_slot.fetch_add<ca::memory_order::relaxed>(1U);
	for (ca::usz i = 0U; i < SLOTS; ++i) {
		const ca::usz slot = (first + i) % SLOTS;
		ca::sys::impl::native_object* expected = nullptr;
		if (slots[slot].compare_exchange_strong(expected, &object))
			return ca::sys::impl::NATIVE | ca::sys::impl::OBJECT | static_cast<int>(slot);
	}
	return failed(ca::errc::too_many_files);
}

[[nodiscard]] auto ca::sys::impl::object_of(const int fd) noexcept -> ca::sys::impl::native_object* {

	const ca::usz slot = static_cast<ca::usz>(fd & ca::sys::impl::NATIVE_MASK);
	return ca::sys::impl::is_object(fd) && slot < SLOTS ? slots[slot].load<ca::memory_order::acquire>() : nullptr;
}

#endif
