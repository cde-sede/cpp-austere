#ifndef ca_primitives_math_atan2pi_hpp
#define ca_primitives_math_atan2pi_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ATAN2PI ------------------------------------------------------------

	namespace math {

		/* @DOC atan2(y, x) / pi. Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto atan2pi(const ca::f32 y, const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::atan2pi(y, x, ignored);
		}

		[[nodiscard]] inline auto atan2pi(const ca::f64 y, const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::atan2pi(y, x, ignored);
		}

		[[nodiscard]] inline auto atan2pi(const long double y, const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::atan2pi(y, x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_atan2pi_hpp
