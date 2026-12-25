#ifndef ca_primitives_math_ln10_hpp
#define ca_primitives_math_ln10_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LN10 ---------------------------------------------------------------

	namespace math {

		/* @DOC The natural logarithm of 10. Rounded to T. */
		template <typename T>
		requires ca::is_floating_point<T>
		inline constexpr T ln10 = static_cast<T>(2.302585092994045684017991454684364208L);

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_ln10_hpp
