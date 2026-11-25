#ifndef ca_primitives_math_atan2_hpp
#define ca_primitives_math_atan2_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ATAN2 --------------------------------------------------------------

	namespace math {

		/* @DOC The angle of (x, y), in [-pi, pi], from both signs. Correctly rounded in the current
		   rounding mode. */
		[[nodiscard]] inline auto atan2(const ca::f32 y, const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::atan2(y, x, ignored);
		}

		[[nodiscard]] inline auto atan2(const ca::f64 y, const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::atan2(y, x, ignored);
		}

		[[nodiscard]] inline auto atan2(const long double y, const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::atan2(y, x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_atan2_hpp
