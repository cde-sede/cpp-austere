#ifndef ca_primitives_math_isgreaterequal_hpp
#define ca_primitives_math_isgreaterequal_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISGREATEREQUAL -----------------------------------------------------

	namespace math {

		/* @DOC x >= y, without raising invalid for a quiet NaN; false when unordered. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto isgreaterequal(const T x, const T y) noexcept -> bool {
			if consteval {
				return x >= y;
			} else {
				return __builtin_isgreaterequal(x, y);
			}
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_isgreaterequal_hpp
