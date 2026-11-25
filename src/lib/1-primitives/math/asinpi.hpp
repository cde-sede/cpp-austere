#ifndef ca_primitives_math_asinpi_hpp
#define ca_primitives_math_asinpi_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ASINPI -------------------------------------------------------------

	namespace math {

		/* @DOC asin(x) / pi. Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto asinpi(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::asinpi(x, ignored);
		}

		[[nodiscard]] inline auto asinpi(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::asinpi(x, ignored);
		}

		[[nodiscard]] inline auto asinpi(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::asinpi(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_asinpi_hpp
