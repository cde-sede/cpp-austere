#ifndef ca_primitives_math_ln2_hpp
#define ca_primitives_math_ln2_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LN2 ----------------------------------------------------------------

	namespace math {

		/* @DOC The natural logarithm of 2. Rounded to T. */
		template <typename T>
		requires ca::is_floating_point<T>
		inline constexpr T ln2 = static_cast<T>(0.693147180559945309417232121458176568L);

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_ln2_hpp
