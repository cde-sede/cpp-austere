#ifndef ca_system_file_impl_handle_of_hpp
#define ca_system_file_impl_handle_of_hpp

#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- HANDLE OF ------------------------------------------------------

		namespace impl {

			/* @DOC The Windows handle behind fd, still owned by it; errc::bad_descriptor when fd is not
			   open. Windows only. */
			[[nodiscard]] auto handle_of(int fd) noexcept -> ca::result<void*>;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_file_impl_handle_of_hpp
