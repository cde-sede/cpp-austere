#ifndef ca_primitives_math_exp10m1_hpp
#define ca_primitives_math_exp10m1_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- EXP10M1 ------------------------------------------------------------

	namespace math {

		/* @DOC 10^x - 1. Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto exp10m1(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::exp10m1(x, ignored);
		}

		[[nodiscard]] inline auto exp10m1(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::exp10m1(x, ignored);
		}

		[[nodiscard]] inline auto exp10m1(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::exp10m1(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_exp10m1_hpp
