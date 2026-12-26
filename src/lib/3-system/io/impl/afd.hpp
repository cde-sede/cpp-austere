#ifndef ca_system_io_impl_afd_hpp
#define ca_system_io_impl_afd_hpp

#include "1-primitives/integers/i32.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- AFD ------------------------------------------------------------

		/* @DOC Asks the driver under Winsock which sockets are ready, as Winsock's own select does:
		   the only readiness Windows reports to a completion port. Undocumented, unchanged since
		   Windows Vista, and what libuv, mio and wepoll rest on. */
		namespace impl {

			/* @DOC IO_STATUS_BLOCK: how a request ended, afd_pending until it has. */
			struct afd_status final {
					using self = ca::sys::impl::afd_status;
					union {
							ca::i32 _status;
							void* _pointer;
					};
					ca::u64 _information;
			}; // struct afd_status

			struct afd_socket final {
					using self = ca::sys::impl::afd_socket;
					ca::u64 _socket;
					ca::u32 _events;
					ca::i32 _status;
			}; // struct afd_socket

			/* @DOC The request, and once it completed the answer: _count sockets that are ready, with
			   what they are ready for. _count sockets follow it in memory. */
			struct afd_request final {
					using self = ca::sys::impl::afd_request;
					ca::i64 _timeout;
					ca::u32 _count;
					ca::u32 _exclusive;
			}; // struct afd_request

			inline constexpr ca::i64 afd_forever = 0x7FFFFFFFFFFFFFFF;

			inline constexpr ca::i32 afd_pending = 0x103;

			/* @DOC The bit of _events set when the socket was closed here. */
			inline constexpr ca::u32 afd_local_close = 0x20U;

			/* @DOC The driver's bits for the sys::epoll_events wanted; errors always are. */
			[[nodiscard]] auto to_afd(ca::u32 wanted) noexcept -> ca::u32;

			/* @DOC The sys::epoll_events of the driver's bits. */
			[[nodiscard]] auto from_afd(ca::u32 events) noexcept -> ca::u32;

			/* @DOC A handle requests are made through, closed with CloseHandle, which ends them. */
			[[nodiscard]] auto afd_open(void) noexcept -> ca::result<void*>;

			/* @DOC Starts request, of size bytes, through afd; it, its sockets and status stay in place
			   until it completed. Then event, when not null, is set, and status posted to the port
			   afd belongs to, when posts. False when it could not start: nothing follows then. */
			[[nodiscard]] auto afd_poll(void* afd, void* event, bool posts, ca::sys::impl::afd_status& status, ca::sys::impl::afd_request& request, ca::usz size) noexcept -> bool;

			/* @DOC Makes the request of status complete now, canceled unless it just did. */
			auto afd_cancel(void* afd, ca::sys::impl::afd_status& status) noexcept -> void;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_io_impl_afd_hpp
