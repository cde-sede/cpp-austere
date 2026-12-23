#ifndef ca_system_memory_impl_page_protection_hpp
#define ca_system_memory_impl_page_protection_hpp

#include "1-primitives/integers/u32.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- PAGE PROTECTION ------------------------------------------------

		namespace impl {

			/* @DOC The PAGE_* constant for sys::protection bits; write implies read. Windows only. */
			[[nodiscard]] auto page_protection(int protection) noexcept -> ca::u32;

		} // namespace impl

	} // namespace sys

} // namespace ca

#endif // ca_system_memory_impl_page_protection_hpp
