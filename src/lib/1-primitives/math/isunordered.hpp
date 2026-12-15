#ifndef ca_primitives_math_isunordered_hpp
#define ca_primitives_math_isunordered_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISUNORDERED --------------------------------------------------------

	namespace math {

		/* @DOC True when x or y is a NaN, so that no order holds between them. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto isunordered(const T x, const T y) noexcept -> bool {
			if consteval {
				return x != x || y != y;
			} else {
				return __builtin_isunordered(x, y);
			}
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_isunordered_hpp
