#ifndef ca_primitives_math_nearbyint_hpp
#define ca_primitives_math_nearbyint_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- NEARBYINT ----------------------------------------------------------

	namespace math {

		/* @DOC The integer x rounds to in the current rounding mode, the floating-point flags
		   untouched. */
		[[nodiscard]] inline auto nearbyint(const ca::f32 x) noexcept -> ca::f32 {
			return ca::math::impl::nearbyint(x);
		}

		[[nodiscard]] inline auto nearbyint(const ca::f64 x) noexcept -> ca::f64 {
			return ca::math::impl::nearbyint(x);
		}

		[[nodiscard]] inline auto nearbyint(const long double x) noexcept -> long double {
			return ca::math::impl::nearbyint(x);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_nearbyint_hpp
