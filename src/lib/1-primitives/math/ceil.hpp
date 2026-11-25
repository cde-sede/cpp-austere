#ifndef ca_primitives_math_ceil_hpp
#define ca_primitives_math_ceil_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- CEIL ---------------------------------------------------------------

	namespace math {

		/* @DOC The least integer not below x. */
		[[nodiscard]] inline auto ceil(const ca::f32 x) noexcept -> ca::f32 {
			return ca::math::impl::ceil(x);
		}

		[[nodiscard]] inline auto ceil(const ca::f64 x) noexcept -> ca::f64 {
			return ca::math::impl::ceil(x);
		}

		[[nodiscard]] inline auto ceil(const long double x) noexcept -> long double {
			return ca::math::impl::ceil(x);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_ceil_hpp
