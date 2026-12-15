#ifndef ca_primitives_floats_f128_hpp
#define ca_primitives_floats_f128_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/integers/bits.hpp"

#if ca_target_feature(f128)


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- F128 ---------------------------------------------------------------

	/* @DOC IEEE 754 binary128, where the compiler has __float128 (ca_target_feature(f128)).
	   Computed in software by the compiler runtime (__addtf3, ...): fine linked as usual,
	   missing from programs linked without libc. Constant expressions need nothing. */
	using f128 = __float128;

	static_assert(ca::bits<ca::f128> == 128U, "ca: f128 requires IEEE 754 binary128");

} // namespace ca

#endif

#endif // ca_primitives_floats_f128_hpp
