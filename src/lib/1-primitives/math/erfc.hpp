#ifndef ca_primitives_math_erfc_hpp
#define ca_primitives_math_erfc_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ERFC ---------------------------------------------------------------

	namespace math {

		/* @DOC The complementary error function 1 - erf x, accurate where it is tiny (it underflows
		   past x = 27 in double). Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto erfc(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::erfc(x, ignored);
		}

		[[nodiscard]] inline auto erfc(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::erfc(x, ignored);
		}

		[[nodiscard]] inline auto erfc(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::erfc(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_erfc_hpp
