#ifndef ca_primitives_math_modf_hpp
#define ca_primitives_math_modf_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- MODF ---------------------------------------------------------------

	namespace math {

		/* @DOC The fraction of x, signed as x; its integer part in whole. */
		[[nodiscard]] inline auto modf(const ca::f32 x, ca::f32& whole) noexcept -> ca::f32 {
			return ca::math::impl::modf(x, &whole);
		}

		[[nodiscard]] inline auto modf(const ca::f64 x, ca::f64& whole) noexcept -> ca::f64 {
			return ca::math::impl::modf(x, &whole);
		}

		[[nodiscard]] inline auto modf(const long double x, long double& whole) noexcept -> long double {
			return ca::math::impl::modf(x, &whole);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_modf_hpp
