#ifndef ca_primitives_math_remainder_hpp
#define ca_primitives_math_remainder_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- REMAINDER ----------------------------------------------------------

	namespace math {

		/* @DOC x - n y, n the quotient x / y rounded to the nearest integer, ties to even: exact.
		   NaN for y zero or x infinite. */
		[[nodiscard]] inline auto remainder(const ca::f32 x, const ca::f32 y) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::remainder(x, y, ignored);
		}

		[[nodiscard]] inline auto remainder(const ca::f64 x, const ca::f64 y) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::remainder(x, y, ignored);
		}

		[[nodiscard]] inline auto remainder(const long double x, const long double y) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::remainder(x, y, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_remainder_hpp
