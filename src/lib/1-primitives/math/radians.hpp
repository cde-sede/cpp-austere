#ifndef ca_primitives_math_radians_hpp
#define ca_primitives_math_radians_hpp

#include "1-primitives/math/pi.hpp"
#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- RADIANS ------------------------------------------------------------

	namespace math {

		/* @DOC An angle in degrees, in radians. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto radians(const T degrees) noexcept -> T {
			return degrees * (ca::math::pi<T> / T{180});
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_radians_hpp
