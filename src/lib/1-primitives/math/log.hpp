#ifndef ca_primitives_math_log_hpp
#define ca_primitives_math_log_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LOG ----------------------------------------------------------------

	namespace math {

		/* @DOC The natural logarithm; -inf at 0, NaN below. Correctly rounded in the current
		   rounding mode. */
		[[nodiscard]] inline auto log(const ca::f32 x) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::log(x, ignored);
		}

		[[nodiscard]] inline auto log(const ca::f64 x) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::log(x, ignored);
		}

		[[nodiscard]] inline auto log(const long double x) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::log(x, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_log_hpp
