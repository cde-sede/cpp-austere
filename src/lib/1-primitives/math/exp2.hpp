#ifndef ca_primitives_math_exp2_hpp
#define ca_primitives_math_exp2_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- EXP2 ---------------------------------------------------------------

	namespace math {

		/* @DOC 2^x. Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto exp2(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::exp2(x, ignored);
		}

		[[nodiscard]] inline auto exp2(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::exp2(x, ignored);
		}

		[[nodiscard]] inline auto exp2(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::exp2(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_exp2_hpp
