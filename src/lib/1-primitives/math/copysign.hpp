#ifndef ca_primitives_math_copysign_hpp
#define ca_primitives_math_copysign_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/traits/is_floating_point.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/remove_cv.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- COPYSIGN -----------------------------------------------------------

	namespace math {

		/* @DOC The magnitude of x with the sign bit of y, zeros and NaNs included. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto copysign(const T x, const T y) noexcept -> T {

			if constexpr (ca::is_same<ca::remove_cv<T>, float>)
				return __builtin_copysignf(x, y);
			else if constexpr (ca::is_same<ca::remove_cv<T>, double>)
				return __builtin_copysign(x, y);
#if ca_target_feature(floats)
			else
				return __builtin_copysignl(x, y);
#endif
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_copysign_hpp
