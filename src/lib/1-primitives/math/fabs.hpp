#ifndef ca_primitives_math_fabs_hpp
#define ca_primitives_math_fabs_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/traits/is_floating_point.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/remove_cv.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FABS ---------------------------------------------------------------

	namespace math {

		/* @DOC The magnitude of x: its sign bit cleared, that of a NaN too. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto fabs(const T x) noexcept -> T {

			if constexpr (ca::is_same<ca::remove_cv<T>, float>)
				return __builtin_fabsf(x);
			else if constexpr (ca::is_same<ca::remove_cv<T>, double>)
				return __builtin_fabs(x);
#if ca_target_feature(floats)
			else
				return __builtin_fabsl(x);
#endif
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_fabs_hpp
