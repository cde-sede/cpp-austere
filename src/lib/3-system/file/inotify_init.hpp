#ifndef ca_system_file_inotify_init_hpp
#define ca_system_file_inotify_init_hpp

#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- INOTIFY INIT ---------------------------------------------------

		/* @DOC A new descriptor that queues the events of the files inotify_add gives it, polls
		   readable while one is queued, and is read with inotify_read. flags: 0, or the OPEN_VALUE
		   of fs::cloexec and fs::nonblock; any other bit fails with errc::invalid_argument.
		   errc::too_many_files past the user's limit. Linux only: errc::not_supported elsewhere.
		   The caller closes it with sys::close, which ends its watches. */
		[[nodiscard]] auto inotify_init(int flags) noexcept -> ca::result<int>;

	} // namespace sys

} // namespace ca

#endif // ca_system_file_inotify_init_hpp
