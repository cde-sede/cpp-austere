#ifndef ca_primitives_math_sqrt2_hpp
#define ca_primitives_math_sqrt2_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SQRT2 --------------------------------------------------------------

	namespace math {

		/* @DOC The square root of 2. Rounded to T. */
		template <typename T>
		requires ca::is_floating_point<T>
		inline constexpr T sqrt2 = static_cast<T>(1.414213562373095048801688724209698079L);

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_sqrt2_hpp
