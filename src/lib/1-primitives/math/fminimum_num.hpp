#ifndef ca_primitives_math_fminimum_num_hpp
#define ca_primitives_math_fminimum_num_hpp

#include "1-primitives/math/fminimum.hpp"
#include "1-primitives/math/isnan.hpp"
#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FMINIMUM NUM -------------------------------------------------------

	namespace math {

		/* @DOC The lesser of x and y, a NaN giving way to a number: NaN only when both are; -0 below +0. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto fminimum_num(const T x, const T y) noexcept -> T {

			if (ca::math::isnan(x) && !ca::math::isnan(y))
				return y;
			if (ca::math::isnan(y) && !ca::math::isnan(x))
				return x;
			return ca::math::fminimum(x, y);
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_fminimum_num_hpp
