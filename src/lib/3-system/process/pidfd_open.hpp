#ifndef ca_system_process_pidfd_open_hpp
#define ca_system_process_pidfd_open_hpp

#include "1-primitives/integers/i32.hpp"
#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- PIDFD OPEN -----------------------------------------------------

		/* @DOC A new descriptor for process pid, close-on-exec, the caller's to close: it is readable
		   (poll, epoll) once the process has ended, reaped or not, and names that process only, even
		   once its id is used again. Open it on a child not yet reaped, whose id cannot be anyone
		   else's. errc::no_process when there is none; errc::not_supported off Linux
		   and Windows, errc::not_implemented before Linux 5.3. */
		[[nodiscard]] auto pidfd_open(ca::i32 pid) noexcept -> ca::result<int>;

	} // namespace sys

} // namespace ca

#endif // ca_system_process_pidfd_open_hpp
