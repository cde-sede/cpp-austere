#ifndef ca_system_process_pidfd_send_signal_hpp
#define ca_system_process_pidfd_send_signal_hpp

#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- PIDFD SEND SIGNAL ----------------------------------------------

		/* @DOC Sends signal (see sys::signals) to the process of pidfd, never to another one that got
		   its id since: errc::no_process once it is reaped. Signal 0 only checks that it exists.
		   errc::not_supported off Linux and Windows. */
		[[nodiscard]] auto pidfd_send_signal(int pidfd, int signal) noexcept -> ca::result<void>;

	} // namespace sys

} // namespace ca

#endif // ca_system_process_pidfd_send_signal_hpp
