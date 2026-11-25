#ifndef ca_primitives_math_log10_hpp
#define ca_primitives_math_log10_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LOG10 --------------------------------------------------------------

	namespace math {

		/* @DOC The base 10 logarithm. Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto log10(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::log10(x, ignored);
		}

		[[nodiscard]] inline auto log10(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::log10(x, ignored);
		}

		[[nodiscard]] inline auto log10(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::log10(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_log10_hpp
