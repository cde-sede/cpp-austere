#ifndef ca_system_file_impl_native_descriptor_hpp
#define ca_system_file_impl_native_descriptor_hpp

#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/memory_order.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- NATIVE DESCRIPTOR ----------------------------------------------

		/* @DOC Descriptors of Windows that are none of the C runtime's, which has room for 2048 and
		   closes a socket as if it were a file. NATIVE marks them, above any descriptor the runtime
		   gives. A socket is its handle (a multiple of 4) divided by 4; any other (a pipe end, an
		   event counter, a process, an epoll set) is OBJECT and a slot of the table of
		   native_object.hpp. */
		namespace impl {

			inline constexpr int NATIVE      = 0x40000000;
			inline constexpr int OBJECT      = 0x20000000;
			inline constexpr int NATIVE_MASK = 0x1FFFFFFF;

			/* @DOC What sys::read, write, close and fcntl do on a native descriptor. */
			struct descriptor_operations final {
					using self = ca::sys::impl::descriptor_operations;
					auto (*_read)(int fd, ca::span<ca::byte> buffer) noexcept -> ca::result<ca::usz>;
					auto (*_write)(int fd, ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz>;
					auto (*_close)(int fd) noexcept -> ca::result<void>;
					auto (*_is_nonblocking)(int fd) noexcept -> ca::result<bool>;
					auto (*_set_nonblocking)(int fd, bool on) noexcept -> ca::result<void>;

					/* @DOC What the AFD driver knows the socket fd by, under any provider layered over it;
					   null for objects. */
					auto (*_base)(int fd) noexcept -> ca::result<ca::u64>;
			}; // struct descriptor_operations

			/* @DOC Set by whatever makes the first descriptor of each kind, so a program without
			   sockets does not link Winsock through sys::read. */
			inline constinit ca::atomic<const ca::sys::impl::descriptor_operations*> socket_operations{nullptr};
			inline constinit ca::atomic<const ca::sys::impl::descriptor_operations*> object_operations{nullptr};

			[[nodiscard]] constexpr auto is_native(const int fd) noexcept -> bool {
				return fd >= ca::sys::impl::NATIVE;
			}

			[[nodiscard]] constexpr auto is_socket(const int fd) noexcept -> bool {
				return fd >= ca::sys::impl::NATIVE && (fd & ca::sys::impl::OBJECT) == 0;
			}

			[[nodiscard]] constexpr auto is_object(const int fd) noexcept -> bool {
				return fd >= ca::sys::impl::NATIVE && (fd & ca::sys::impl::OBJECT) != 0;
			}

			/* @DOC The operations of fd, a native descriptor; null when no such one was ever made. */
			[[nodiscard]] inline auto operations_of(const int fd) noexcept -> const ca::sys::impl::descriptor_operations* {

				const auto& operations = ca::sys::impl::is_socket(fd) ? ca::sys::impl::socket_operations : ca::sys::impl::object_operations;
				return operations.load<ca::memory_order::acquire>();
			}

			/* @DOC Called when a read (events readable) or a write (writable) on fd would have had to
			   wait, or bytes were written for fd to read: an epoll set that watches it with edge
			   reports the next such event again. Null until one does. */
			inline constinit ca::atomic<auto (*)(int fd, ca::u32 events) noexcept -> void> changed{nullptr};

			/* @DOC Called before fd is closed: epoll sets stop watching it. Null until there is one. */
			inline constinit ca::atomic<auto (*)(int fd) noexcept -> void> closing{nullptr};

			inline auto report_change(const int fd, const ca::u32 events) noexcept -> void {

				const auto notify = ca::sys::impl::changed.load<ca::memory_order::acquire>();
				if (notify != nullptr) [[unlikely]]
					notify(fd, events);
			}

			inline auto report_closing(const int fd) noexcept -> void {

				const auto notify = ca::sys::impl::closing.load<ca::memory_order::acquire>();
				if (notify != nullptr)
					notify(fd);
			}

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_file_impl_native_descriptor_hpp
