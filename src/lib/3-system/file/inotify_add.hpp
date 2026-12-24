#ifndef ca_system_file_inotify_add_hpp
#define ca_system_file_inotify_add_hpp

#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- INOTIFY ADD ----------------------------------------------------

		/* @DOC inotify descriptor fd watches path for events (file_events bits); returns the watch's
		   number, which its events carry. A directory reports its entries too, not those of its
		   subdirectories. A watch belongs to the file, not to the name: a file already watched
		   gets the new events under the same number. errc::no_space past the user's limit of
		   watches. */
		[[nodiscard]] auto inotify_add(int fd, const char* path, ca::u32 events) noexcept -> ca::result<int>;

	} // namespace sys

} // namespace ca

#endif // ca_system_file_inotify_add_hpp
