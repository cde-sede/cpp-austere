#ifndef ca_primitives_math_isnormal_hpp
#define ca_primitives_math_isnormal_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISNORMAL -----------------------------------------------------------

	namespace math {

		/* @DOC True when x is normal: finite, not zero, not subnormal. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto isnormal(const T x) noexcept -> bool {
			return __builtin_isnormal(x);
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_isnormal_hpp
