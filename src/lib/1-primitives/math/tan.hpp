#ifndef ca_primitives_math_tan_hpp
#define ca_primitives_math_tan_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TAN ----------------------------------------------------------------

	namespace math {

		/* @DOC The tangent of x radians. Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto tan(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::tan(x, ignored);
		}

		[[nodiscard]] inline auto tan(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::tan(x, ignored);
		}

		[[nodiscard]] inline auto tan(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::tan(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_tan_hpp
