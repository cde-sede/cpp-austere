#ifndef ca_system_file_impl_wide_path_hpp
#define ca_system_file_impl_wide_path_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- WIDE PATH ------------------------------------------------------

		namespace impl {

			inline constexpr ca::usz WIDE_PATH_CAPACITY = 4096U;

			/* @DOC Writes path, UTF-8, into into as NUL-terminated UTF-16. errc::invalid_argument when
			   it is not valid UTF-8, errc::name_too_long when it does not fit. Windows only. */
			[[nodiscard]] auto wide_path(const char* path, wchar_t (&into)[WIDE_PATH_CAPACITY]) noexcept -> ca::result<void>;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_file_impl_wide_path_hpp
