#ifndef ca_system_process_signalfd_hpp
#define ca_system_process_signalfd_hpp

#include "2-vocabulary/result.hpp"
#include "3-system/process/signal_set.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- SIGNALFD -------------------------------------------------------

		/* @DOC A new descriptor that polls readable while a signal of set is pending for the reading
		   thread or its process; signalfd_read takes them. Block set first (sigprocmask), in every
		   thread, or the signals keep going to their handlers. kill and stop in set are ignored.
		   flags: 0, or the OPEN_VALUE of fs::cloexec and fs::nonblock; any other bit fails with
		   errc::invalid_argument. Linux only: errc::not_supported elsewhere. The caller closes it
		   with sys::close. */
		[[nodiscard]] auto signalfd(const ca::sys::signal_set& set, int flags) noexcept -> ca::result<int>;

	} // namespace sys

} // namespace ca

#endif // ca_system_process_signalfd_hpp
