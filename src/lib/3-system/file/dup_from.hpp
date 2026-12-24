#ifndef ca_system_file_dup_from_hpp
#define ca_system_file_dup_from_hpp

#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- DUP FROM -------------------------------------------------------

		/* @DOC sys::dup, the new descriptor being the lowest free one from minimum up: 3 keeps it off
		   the standard streams. */
		[[nodiscard]] auto dup_from(int fd, int minimum, bool cloexec) noexcept -> ca::result<int>;

	} // namespace sys

} // namespace ca

#endif // ca_system_file_dup_from_hpp
