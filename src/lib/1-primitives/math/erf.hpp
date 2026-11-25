#ifndef ca_primitives_math_erf_hpp
#define ca_primitives_math_erf_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ERF ----------------------------------------------------------------

	namespace math {

		/* @DOC The error function, 2 / sqrt(pi) times the integral of e^(-t^2) from 0 to x.
		   Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto erf(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::erf(x, ignored);
		}

		[[nodiscard]] inline auto erf(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::erf(x, ignored);
		}

		[[nodiscard]] inline auto erf(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::erf(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_erf_hpp
