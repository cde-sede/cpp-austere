#ifndef ca_primitives_math_issignaling_hpp
#define ca_primitives_math_issignaling_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISSIGNALING --------------------------------------------------------

	namespace math {

		/* @DOC True when x is a signaling NaN (ca::limits<T>::signaling_nan); any arithmetic on one
		   gives a quiet NaN and raises invalid. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto issignaling(const T x) noexcept -> bool {
			return __builtin_issignaling(x);
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_issignaling_hpp
