#ifndef ca_primitives_math_isless_hpp
#define ca_primitives_math_isless_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISLESS -------------------------------------------------------------

	namespace math {

		/* @DOC x < y, without raising invalid for a quiet NaN; false when unordered. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto isless(const T x, const T y) noexcept -> bool {
			if consteval {
				return x < y;
			} else {
				return __builtin_isless(x, y);
			}
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_isless_hpp
