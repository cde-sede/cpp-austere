#ifndef ca_primitives_math_scalbn_hpp
#define ca_primitives_math_scalbn_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SCALBN -------------------------------------------------------------

	namespace math {

		/* @DOC x 2^n, as ldexp. */
		[[nodiscard]] inline auto scalbn(const ca::f32 x, const int n) noexcept -> ca::f32 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::scalbln(x, n, ignored);
		}

		[[nodiscard]] inline auto scalbn(const ca::f64 x, const int n) noexcept -> ca::f64 {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::scalbln(x, n, ignored);
		}

		[[nodiscard]] inline auto scalbn(const long double x, const int n) noexcept -> long double {

			ca::math::impl::status ignored = ca::math::impl::status::none;
			return ca::math::impl::scalbln(x, n, ignored);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_scalbn_hpp
