#ifndef ca_primitives_math_sign_hpp
#define ca_primitives_math_sign_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SIGN ---------------------------------------------------------------

	namespace math {

		/* @DOC -1, 0 or 1 as x is negative, zero or positive; a zero keeps its sign and a NaN stays one. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto sign(const T x) noexcept -> T {

			if (x > T{0})
				return T{1};
			if (x < T{0})
				return T{-1};
			return x;
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_sign_hpp
