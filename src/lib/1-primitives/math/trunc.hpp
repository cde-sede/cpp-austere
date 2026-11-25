#ifndef ca_primitives_math_trunc_hpp
#define ca_primitives_math_trunc_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TRUNC --------------------------------------------------------------

	namespace math {

		/* @DOC x without its fraction: the integer toward zero. */
		[[nodiscard]] inline auto trunc(const ca::f32 x) noexcept -> ca::f32 {
			return ca::math::impl::trunc(x);
		}

		[[nodiscard]] inline auto trunc(const ca::f64 x) noexcept -> ca::f64 {
			return ca::math::impl::trunc(x);
		}

		[[nodiscard]] inline auto trunc(const long double x) noexcept -> long double {
			return ca::math::impl::trunc(x);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_trunc_hpp
