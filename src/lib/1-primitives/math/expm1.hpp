#ifndef ca_primitives_math_expm1_hpp
#define ca_primitives_math_expm1_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- EXPM1 --------------------------------------------------------------

	namespace math {

		/* @DOC e^x - 1, exact to the last bit near 0 too. Correctly rounded in the current rounding
		   mode. */
		[[nodiscard]] inline auto expm1(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::expm1(x, ignored);
		}

		[[nodiscard]] inline auto expm1(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::expm1(x, ignored);
		}

		[[nodiscard]] inline auto expm1(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::expm1(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_expm1_hpp
