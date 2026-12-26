#ifndef ca_system_io_impl_poll_set_hpp
#define ca_system_io_impl_poll_set_hpp

#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "3-system/io/epoll_event.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- POLL SET -------------------------------------------------------

		/* @DOC What the epoll calls are on Windows: a completion port, and for each descriptor watched
		   one block with a request in flight. A socket's is made to the AFD driver; a pipe, an
		   event counter or a process is waited for by the system's thread pool, which posts to the
		   port. A descriptor reported is asked about again by the next wait: level triggering. With
		   edge, not until a call on it failed with errc::try_again. */
		namespace impl {

			[[nodiscard]] auto poll_set_create(void) noexcept -> ca::result<int>;

			[[nodiscard]] auto poll_set_control(int epfd, int op, int fd, const ca::sys::epoll_event* event) noexcept -> ca::result<void>;

			[[nodiscard]] auto poll_set_wait(int epfd, ca::span<ca::sys::epoll_event> reported, ca::i64 timeout_ns) noexcept -> ca::result<ca::usz>;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_io_impl_poll_set_hpp
