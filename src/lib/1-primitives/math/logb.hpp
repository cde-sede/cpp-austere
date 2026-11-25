#ifndef ca_primitives_math_logb_hpp
#define ca_primitives_math_logb_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LOGB ---------------------------------------------------------------

	namespace math {

		/* @DOC The exponent of x, floor(log2 |x|), as a float; -inf at 0. */
		[[nodiscard]] inline auto logb(const ca::f32 x) noexcept -> ca::f32 {
			return ca::math::impl::logb(x);
		}

		[[nodiscard]] inline auto logb(const ca::f64 x) noexcept -> ca::f64 {
			return ca::math::impl::logb(x);
		}

		[[nodiscard]] inline auto logb(const long double x) noexcept -> long double {
			return ca::math::impl::logb(x);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_logb_hpp
