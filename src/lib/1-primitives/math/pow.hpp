#ifndef ca_primitives_math_pow_hpp
#define ca_primitives_math_pow_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- POW ----------------------------------------------------------------

	namespace math {

		/* @DOC x^y, as C defines it for every x and y. Correctly rounded in the current rounding
		   mode. */
		[[nodiscard]] inline auto pow(const ca::f32 x, const ca::f32 y) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::pow(x, y, ignored);
		}

		[[nodiscard]] inline auto pow(const ca::f64 x, const ca::f64 y) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::pow(x, y, ignored);
		}

		[[nodiscard]] inline auto pow(const long double x, const long double y) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::pow(x, y, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_pow_hpp
