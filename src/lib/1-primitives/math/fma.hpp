#ifndef ca_primitives_math_fma_hpp
#define ca_primitives_math_fma_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FMA ----------------------------------------------------------------

	namespace math {

		/* @DOC x y + z rounded once: the FMA instruction when the processor has one, exact integer
		   arithmetic otherwise. */
		[[nodiscard]] inline auto fma(const ca::f32 x, const ca::f32 y, const ca::f32 z) noexcept -> ca::f32 {
			return ca::math::impl::fma(x, y, z);
		}

		[[nodiscard]] inline auto fma(const ca::f64 x, const ca::f64 y, const ca::f64 z) noexcept -> ca::f64 {
			return ca::math::impl::fma(x, y, z);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_fma_hpp
