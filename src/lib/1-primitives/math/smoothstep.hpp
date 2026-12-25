#ifndef ca_primitives_math_smoothstep_hpp
#define ca_primitives_math_smoothstep_hpp

#include "1-primitives/math/inverse_lerp.hpp"
#include "1-primitives/numeric/clamp.hpp"
#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SMOOTHSTEP ---------------------------------------------------------

	namespace math {

		/* @DOC 0 below a, 1 above b, 3 t^2 - 2 t^3 between, flat at both ends. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto smoothstep(const T a, const T b, const T x) noexcept -> T {

			const T t = ca::clamp(ca::math::inverse_lerp(a, b, x), T{0}, T{1});
			return t * t * (T{3} - T{2} * t);
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_smoothstep_hpp
