#ifndef ca_primitives_math_lgamma_hpp
#define ca_primitives_math_lgamma_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LGAMMA -------------------------------------------------------------

	namespace math {

		/* @DOC ln |gamma x|, +inf at the poles (0 and the negative integers); with sign, the sign of
		   gamma x too (1 at the poles, as -1 at -0). Correctly rounded in the current rounding
		   mode. */
		[[nodiscard]] inline auto lgamma(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::lgamma(x, ignored);
		}

		[[nodiscard]] inline auto lgamma(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::lgamma(x, ignored);
		}

		[[nodiscard]] inline auto lgamma(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::lgamma(x, ignored);
		}

		[[nodiscard]] inline auto lgamma(const ca::f32 x, int& sign) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::lgamma(x, sign, ignored);
		}

		[[nodiscard]] inline auto lgamma(const ca::f64 x, int& sign) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::lgamma(x, sign, ignored);
		}

		[[nodiscard]] inline auto lgamma(const long double x, int& sign) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::lgamma(x, sign, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_lgamma_hpp
