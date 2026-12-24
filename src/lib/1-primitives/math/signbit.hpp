#ifndef ca_primitives_math_signbit_hpp
#define ca_primitives_math_signbit_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/traits/is_floating_point.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/remove_cv.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SIGNBIT ------------------------------------------------------------

	namespace math {

		/* @DOC True when the sign bit of x is set: negative numbers, -0, -inf, NaNs so made. At compile
		   time through copysign: clang does not evaluate the signbit builtin there. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto signbit(const T x) noexcept -> bool {
			if consteval {
				if constexpr (ca::is_same<ca::remove_cv<T>, float>)
					return __builtin_copysignf(1.0F, x) < 0.0F;
				else if constexpr (ca::is_same<ca::remove_cv<T>, double>)
					return __builtin_copysign(1.0, x) < 0.0;
#if ca_target_feature(floats)
				else
					return __builtin_copysignl(T{1}, x) < T{0};
#endif
			} else {
				return __builtin_signbit(x) != 0;
			}
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_signbit_hpp
