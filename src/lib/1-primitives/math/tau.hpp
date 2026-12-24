#ifndef ca_primitives_math_tau_hpp
#define ca_primitives_math_tau_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TAU ----------------------------------------------------------------

	namespace math {

		/* @DOC One turn in radians, 2 pi. Rounded to T. */
		template <typename T>
		requires ca::is_floating_point<T>
		inline constexpr T tau = static_cast<T>(6.283185307179586476925286766559005768L);

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_tau_hpp
