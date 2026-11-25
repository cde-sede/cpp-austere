#ifndef ca_primitives_math_exp2m1_hpp
#define ca_primitives_math_exp2m1_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- EXP2M1 -------------------------------------------------------------

	namespace math {

		/* @DOC 2^x - 1. Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto exp2m1(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::exp2m1(x, ignored);
		}

		[[nodiscard]] inline auto exp2m1(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::exp2m1(x, ignored);
		}

		[[nodiscard]] inline auto exp2m1(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::exp2m1(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_exp2m1_hpp
