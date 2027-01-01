#ifndef ca_primitives_utility_opaque_hpp
#define ca_primitives_utility_opaque_hpp

#include "1-primitives/integers/u64.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- OPAQUE -------------------------------------------------------------

	/* @DOC value, as one the compiler knows nothing of: what it learned of it before (that it is
	   zero or all ones, that it is the result of a comparison) is forgotten. For the masks code
	   handling secrets selects with: without it a compiler may turn `a & mask` into a branch on
	   what the mask was made from, and the time taken then tells the secret. No instruction is
	   added; when evaluated at compile time, value itself. */
	[[nodiscard]] constexpr auto opaque(ca::u64 value) noexcept -> ca::u64 {
		if !consteval {
			__asm__ volatile("" : "+r"(value));
		}
		return value;
	}

} // namespace ca

#endif // ca_primitives_utility_opaque_hpp
