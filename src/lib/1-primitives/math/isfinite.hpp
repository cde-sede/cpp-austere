#ifndef ca_primitives_math_isfinite_hpp
#define ca_primitives_math_isfinite_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISFINITE -----------------------------------------------------------

	namespace math {

		/* @DOC True when x is neither infinite nor a NaN. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto isfinite(const T x) noexcept -> bool {
			return __builtin_isfinite(x);
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_isfinite_hpp
