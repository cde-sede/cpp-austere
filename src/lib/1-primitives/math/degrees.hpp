#ifndef ca_primitives_math_degrees_hpp
#define ca_primitives_math_degrees_hpp

#include "1-primitives/math/pi.hpp"
#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DEGREES ------------------------------------------------------------

	namespace math {

		/* @DOC An angle in radians, in degrees. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto degrees(const T radians) noexcept -> T {
			return radians * (T{180} / ca::math::pi<T>);
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_degrees_hpp
