#ifndef ca_system_file_impl_status_of_handle_hpp
#define ca_system_file_impl_status_of_handle_hpp

#include "2-vocabulary/result.hpp"
#include "3-system/file/file_status.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- STATUS OF HANDLE -----------------------------------------------

		namespace impl {

			/* @DOC What Windows reports about an open handle. Permissions are 0777 for a directory,
			   0444 for a read-only file, else 0666; user and group are 0. Windows only. */
			[[nodiscard]] auto status_of_handle(void* handle) noexcept -> ca::result<ca::sys::file_status>;

			/* @DOC The same for the file at path; follow: the target of a symlink, not the link.
			   Windows only. */
			[[nodiscard]] auto status_of_path(const char* path, bool follow) noexcept -> ca::result<ca::sys::file_status>;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_file_impl_status_of_handle_hpp
