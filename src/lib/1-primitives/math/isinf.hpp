#ifndef ca_primitives_math_isinf_hpp
#define ca_primitives_math_isinf_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISINF --------------------------------------------------------------

	namespace math {

		/* @DOC True when x is an infinity, of either sign. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto isinf(const T x) noexcept -> bool {
			return __builtin_isinf(x);
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_isinf_hpp
