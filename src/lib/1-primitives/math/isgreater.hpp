#ifndef ca_primitives_math_isgreater_hpp
#define ca_primitives_math_isgreater_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISGREATER ----------------------------------------------------------

	namespace math {

		/* @DOC x > y, without raising invalid for a quiet NaN; false when unordered. At compile
		   time the operator: clang does not evaluate these builtins there, and nothing raises. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto isgreater(const T x, const T y) noexcept -> bool {
			if consteval {
				return x > y;
			} else {
				return __builtin_isgreater(x, y);
			}
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_isgreater_hpp
