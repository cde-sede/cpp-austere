#ifndef ca_primitives_math_fmaximum_hpp
#define ca_primitives_math_fmaximum_hpp

#include "1-primitives/math/isnan.hpp"
#include "1-primitives/math/isunordered.hpp"
#include "1-primitives/math/signbit.hpp"
#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FMAXIMUM -----------------------------------------------------------

	namespace math {

		/* @DOC The greater of x and y as IEEE 754-2019 orders them: NaN when either is, +0 above -0. fmax
		   skips a NaN instead. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto fmaximum(const T x, const T y) noexcept -> T {

			if (ca::math::isunordered(x, y)) {
				if consteval {
					return ca::math::isnan(x) ? x : y;
				} else {
					return x + y;
				}
			}
			if (x == y)
				return ca::math::signbit(x) ? y : x;
			return x > y ? x : y;
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_fmaximum_hpp
