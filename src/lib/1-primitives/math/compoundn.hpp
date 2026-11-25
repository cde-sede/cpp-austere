#ifndef ca_primitives_math_compoundn_hpp
#define ca_primitives_math_compoundn_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/functions.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- COMPOUNDN ----------------------------------------------------------

	namespace math {

		/* @DOC (1 + x)^n, n an integer, x >= -1. Correctly rounded in the current rounding mode. */
		[[nodiscard]] inline auto compoundn(const ca::f32 x, const long long n) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::compoundn(x, n, ignored);
		}

		[[nodiscard]] inline auto compoundn(const ca::f64 x, const long long n) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::compoundn(x, n, ignored);
		}

		[[nodiscard]] inline auto compoundn(const long double x, const long long n) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::compoundn(x, n, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_compoundn_hpp
