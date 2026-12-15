#ifndef ca_primitives_math_isnan_hpp
#define ca_primitives_math_isnan_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISNAN --------------------------------------------------------------

	namespace math {

		/* @DOC True when x is a NaN, quiet or signaling. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto isnan(const T x) noexcept -> bool {
			return __builtin_isnan(x);
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_isnan_hpp
