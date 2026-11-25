#ifndef ca_primitives_math_tgamma_hpp
#define ca_primitives_math_tgamma_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TGAMMA -------------------------------------------------------------

	namespace math {

		/* @DOC The gamma function, (x - 1)! at the positive integers (exact while representable);
		   NaN at the negative integers, +-inf at +-0. Correctly rounded in the current rounding
		   mode. */
		[[nodiscard]] inline auto tgamma(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::tgamma(x, ignored);
		}

		[[nodiscard]] inline auto tgamma(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::tgamma(x, ignored);
		}

		[[nodiscard]] inline auto tgamma(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::tgamma(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_tgamma_hpp
