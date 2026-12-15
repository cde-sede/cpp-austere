#ifndef ca_primitives_math_islessgreater_hpp
#define ca_primitives_math_islessgreater_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISLESSGREATER ------------------------------------------------------

	namespace math {

		/* @DOC x < y or x > y, without raising invalid for a quiet NaN; false when unordered
		   or equal. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto islessgreater(const T x, const T y) noexcept -> bool {
			if consteval {
				return x < y || x > y;
			} else {
				return __builtin_islessgreater(x, y);
			}
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_islessgreater_hpp
