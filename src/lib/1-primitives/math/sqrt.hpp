#ifndef ca_primitives_math_sqrt_hpp
#define ca_primitives_math_sqrt_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SQRT ---------------------------------------------------------------

	namespace math {

		/* @DOC The square root, correctly rounded; NaN below zero, -0 at -0. */
		[[nodiscard]] inline auto sqrt(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::sqrt(x, ignored);
		}

		[[nodiscard]] inline auto sqrt(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::sqrt(x, ignored);
		}

		[[nodiscard]] inline auto sqrt(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::sqrt(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_sqrt_hpp
