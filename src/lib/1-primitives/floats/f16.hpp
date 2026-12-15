#ifndef ca_primitives_floats_f16_hpp
#define ca_primitives_floats_f16_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/integers/bits.hpp"

#if ca_target_feature(f16)


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- F16 ----------------------------------------------------------------

	/* @DOC IEEE 754 binary16, where the compiler has _Float16 (ca_target_feature(f16)): for
	   storage and exchange. Arithmetic and conversions are the compiler runtime's
	   (__extendhfsf2, ...) unless the CPU has them (F16C, AVX512-FP16): fine linked as usual,
	   missing from programs linked without libc. */
	using f16 = _Float16;

	static_assert(ca::bits<ca::f16> == 16U && __FLT16_MANT_DIG__ == 11, "ca: f16 requires IEEE 754 binary16");

} // namespace ca

#endif

#endif // ca_primitives_floats_f16_hpp
