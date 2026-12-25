#ifndef ca_primitives_math_inverse_lerp_hpp
#define ca_primitives_math_inverse_lerp_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- INVERSE LERP -------------------------------------------------------

	namespace math {

		/* @DOC Where x lies between a and b: 0 at a, 1 at b, the t for which lerp(a, b, t) is x.
		   Not finite when a == b. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto inverse_lerp(const T a, const T b, const T x) noexcept -> T {
			return (x - a) / (b - a);
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_inverse_lerp_hpp
