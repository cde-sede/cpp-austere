#ifndef ca_system_process_signalfd_read_hpp
#define ca_system_process_signalfd_read_hpp

#include "2-vocabulary/result.hpp"
#include "3-system/process/signal_info.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- SIGNALFD READ --------------------------------------------------

		/* @DOC Takes one pending signal from signalfd descriptor fd, lowest number first. With none
		   pending it waits, or, nonblocking, fails with errc::try_again; interrupted calls are
		   restarted. */
		[[nodiscard]] auto signalfd_read(int fd) noexcept -> ca::result<ca::sys::signal_info>;

	} // namespace sys

} // namespace ca

#endif // ca_system_process_signalfd_read_hpp
