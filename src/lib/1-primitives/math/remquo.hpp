#ifndef ca_primitives_math_remquo_hpp
#define ca_primitives_math_remquo_hpp

#include "1-primitives/floats/f32.hpp"
#include "1-primitives/floats/f64.hpp"
#include "1-primitives/math/impl/exact.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- REMQUO -------------------------------------------------------------

	namespace math {

		/* @DOC remainder, and in quotient the sign of x / y and its 3 low bits. */
		[[nodiscard]] inline auto remquo(const ca::f32 x, const ca::f32 y, int& quotient) noexcept -> ca::f32 {
			return ca::math::impl::remquo(x, y, &quotient);
		}

		[[nodiscard]] inline auto remquo(const ca::f64 x, const ca::f64 y, int& quotient) noexcept -> ca::f64 {
			return ca::math::impl::remquo(x, y, &quotient);
		}

		[[nodiscard]] inline auto remquo(const long double x, const long double y, int& quotient) noexcept -> long double {
			return ca::math::impl::remquo(x, y, &quotient);
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_remquo_hpp
