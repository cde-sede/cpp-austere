#ifndef ca_primitives_math_tanh_hpp
#define ca_primitives_math_tanh_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TANH ---------------------------------------------------------------

	namespace math {

		/* @DOC The hyperbolic tangent. Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto tanh(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::tanh(x, ignored);
		}

		[[nodiscard]] inline auto tanh(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::tanh(x, ignored);
		}

		[[nodiscard]] inline auto tanh(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::tanh(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_tanh_hpp
