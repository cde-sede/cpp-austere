#ifndef ca_primitives_math_pi_hpp
#define ca_primitives_math_pi_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PI -----------------------------------------------------------------

	namespace math {

		/* @DOC The circumference of a circle over its diameter. Rounded to T. */
		template <typename T>
		requires ca::is_floating_point<T>
		inline constexpr T pi = static_cast<T>(3.141592653589793238462643383279502884L);

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_pi_hpp
