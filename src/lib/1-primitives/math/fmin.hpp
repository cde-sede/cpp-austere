#ifndef ca_primitives_math_fmin_hpp
#define ca_primitives_math_fmin_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FMIN ---------------------------------------------------------------

	namespace math {

		/* @DOC The smaller of x and y; NaN only when both are. */
		[[nodiscard]] inline auto fmin(const ca::f32 x, const ca::f32 y) noexcept -> ca::f32 {
			return ca::math::impl::fmin(x, y);
		}

		[[nodiscard]] inline auto fmin(const ca::f64 x, const ca::f64 y) noexcept -> ca::f64 {
			return ca::math::impl::fmin(x, y);
		}

		[[nodiscard]] inline auto fmin(const long double x, const long double y) noexcept -> long double {
			return ca::math::impl::fmin(x, y);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_fmin_hpp
