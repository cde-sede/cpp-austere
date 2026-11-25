#ifndef ca_primitives_math_round_hpp
#define ca_primitives_math_round_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ROUND --------------------------------------------------------------

	namespace math {

		/* @DOC The nearest integer, halves away from zero. */
		[[nodiscard]] inline auto round(const ca::f32 x) noexcept -> ca::f32 {
			return ca::math::impl::round(x);
		}

		[[nodiscard]] inline auto round(const ca::f64 x) noexcept -> ca::f64 {
			return ca::math::impl::round(x);
		}

		[[nodiscard]] inline auto round(const long double x) noexcept -> long double {
			return ca::math::impl::round(x);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_round_hpp
