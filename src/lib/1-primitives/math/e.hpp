#ifndef ca_primitives_math_e_hpp
#define ca_primitives_math_e_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- E ------------------------------------------------------------------

	namespace math {

		/* @DOC The base of the natural logarithm. Rounded to T. */
		template <typename T>
		requires ca::is_floating_point<T>
		inline constexpr T e = static_cast<T>(2.718281828459045235360287471352662498L);

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_e_hpp
