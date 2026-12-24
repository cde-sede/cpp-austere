#ifndef ca_system_file_inotify_remove_hpp
#define ca_system_file_inotify_remove_hpp

#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- INOTIFY REMOVE -------------------------------------------------

		/* @DOC Ends watch of inotify descriptor fd: its events already queued still come, then one
		   file_events::ignored. errc::invalid_argument when fd has no such watch. */
		[[nodiscard]] auto inotify_remove(int fd, int watch) noexcept -> ca::result<void>;

	} // namespace sys

} // namespace ca

#endif // ca_system_file_inotify_remove_hpp
