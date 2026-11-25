#ifndef ca_primitives_math_frexp_hpp
#define ca_primitives_math_frexp_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FREXP --------------------------------------------------------------

	namespace math {

		/* @DOC x as m 2^e, |m| in [1/2, 1) (m = x for 0, infinities and NaN); e in exponent. */
		[[nodiscard]] inline auto frexp(const ca::f32 x, int& exponent) noexcept -> ca::f32 {
			return ca::math::impl::frexp(x, &exponent);
		}

		[[nodiscard]] inline auto frexp(const ca::f64 x, int& exponent) noexcept -> ca::f64 {
			return ca::math::impl::frexp(x, &exponent);
		}

		[[nodiscard]] inline auto frexp(const long double x, int& exponent) noexcept -> long double {
			return ca::math::impl::frexp(x, &exponent);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_frexp_hpp
