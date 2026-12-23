#ifndef ca_system_error_impl_windows_error_hpp
#define ca_system_error_impl_windows_error_hpp

#include "2-vocabulary/error.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- WINDOWS ERROR --------------------------------------------------

		namespace impl {

			/* @DOC GetLastError() as an errc code, recorded as the last error: errc::io_error when
			   no code fits. Windows only. */
			[[nodiscard]] auto windows_error(void) noexcept -> ca::error;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_error_impl_windows_error_hpp
