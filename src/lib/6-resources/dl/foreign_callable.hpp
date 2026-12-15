#ifndef ca_resources_dl_foreign_callable_hpp
#define ca_resources_dl_foreign_callable_hpp

#include "6-resources/dl/impl/foreign.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DL -----------------------------------------------------------------

	namespace dl {


		// -- FOREIGN CALLABLE -----------------------------------------------

		/* @DOC Whether the calling thread may call foreign code (dl::foreign_call): any thread in a program libc
		   started; in one ca's runtime started, the thread that loaded the first
		   dl::foreign_library, once it has. */
		[[nodiscard]] inline auto foreign_callable(void) noexcept -> bool {
			return ca::dl::impl::foreign_callable();
		}

	} // namespace dl

} // namespace ca

#endif // ca_resources_dl_foreign_callable_hpp
