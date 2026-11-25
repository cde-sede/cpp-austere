#ifndef ca_primitives_math_acosh_hpp
#define ca_primitives_math_acosh_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ACOSH --------------------------------------------------------------

	namespace math {

		/* @DOC The inverse hyperbolic cosine, x >= 1. Correctly rounded in the current rounding
		   mode. */
		[[nodiscard]] inline auto acosh(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::acosh(x, ignored);
		}

		[[nodiscard]] inline auto acosh(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::acosh(x, ignored);
		}

		[[nodiscard]] inline auto acosh(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::acosh(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_acosh_hpp
