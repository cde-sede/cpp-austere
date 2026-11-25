#ifndef ca_primitives_math_fmax_hpp
#define ca_primitives_math_fmax_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FMAX ---------------------------------------------------------------

	namespace math {

		/* @DOC The larger of x and y; NaN only when both are. */
		[[nodiscard]] inline auto fmax(const ca::f32 x, const ca::f32 y) noexcept -> ca::f32 {
			return ca::math::impl::fmax(x, y);
		}

		[[nodiscard]] inline auto fmax(const ca::f64 x, const ca::f64 y) noexcept -> ca::f64 {
			return ca::math::impl::fmax(x, y);
		}

		[[nodiscard]] inline auto fmax(const long double x, const long double y) noexcept -> long double {
			return ca::math::impl::fmax(x, y);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_fmax_hpp
