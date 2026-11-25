#ifndef ca_primitives_math_sinpi_hpp
#define ca_primitives_math_sinpi_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SINPI --------------------------------------------------------------

	namespace math {

		/* @DOC sin(pi x): x in half-turns, exact at the multiples of 1/2. Correctly rounded in the
		   current rounding mode. */
		[[nodiscard]] inline auto sinpi(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::sinpi(x, ignored);
		}

		[[nodiscard]] inline auto sinpi(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::sinpi(x, ignored);
		}

		[[nodiscard]] inline auto sinpi(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::sinpi(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_sinpi_hpp
