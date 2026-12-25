#ifndef ca_primitives_math_fminimum_hpp
#define ca_primitives_math_fminimum_hpp

#include "1-primitives/math/isnan.hpp"
#include "1-primitives/math/isunordered.hpp"
#include "1-primitives/math/signbit.hpp"
#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FMINIMUM -----------------------------------------------------------

	namespace math {

		/* @DOC The lesser of x and y as IEEE 754-2019 orders them: NaN when either is, -0 below +0. fmin
		   skips a NaN instead. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto fminimum(const T x, const T y) noexcept -> T {

			if (ca::math::isunordered(x, y)) {
				if consteval {
					return ca::math::isnan(x) ? x : y;
				} else {
					return x + y;
				}
			}
			if (x == y)
				return ca::math::signbit(x) ? x : y;
			return x < y ? x : y;
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_fminimum_hpp
