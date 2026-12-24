#ifndef ca_system_process_signalfd_change_hpp
#define ca_system_process_signalfd_change_hpp

#include "2-vocabulary/result.hpp"
#include "3-system/process/signal_set.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- SIGNALFD CHANGE ------------------------------------------------

		/* @DOC signalfd descriptor fd takes the signals of set from now on, instead of those it took.
		   The blocked signals are not changed. errc::invalid_argument when fd is no signalfd. */
		[[nodiscard]] auto signalfd_change(int fd, const ca::sys::signal_set& set) noexcept -> ca::result<void>;

	} // namespace sys

} // namespace ca

#endif // ca_system_process_signalfd_change_hpp
