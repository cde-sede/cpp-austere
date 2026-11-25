#ifndef ca_primitives_math_cos_hpp
#define ca_primitives_math_cos_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- COS ----------------------------------------------------------------

	namespace math {

		/* @DOC The cosine of x radians. Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto cos(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::cos(x, ignored);
		}

		[[nodiscard]] inline auto cos(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::cos(x, ignored);
		}

		[[nodiscard]] inline auto cos(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::cos(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_cos_hpp
