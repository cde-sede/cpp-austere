#ifndef ca_primitives_math_isclose_hpp
#define ca_primitives_math_isclose_hpp

#include "1-primitives/math/fabs.hpp"
#include "1-primitives/math/isfinite.hpp"
#include "1-primitives/numeric/max.hpp"
#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISCLOSE ------------------------------------------------------------

	namespace math {

		/* @DOC Whether a and b differ by at most relative times the larger magnitude, or by at most
		   absolute: Python's math.isclose. Nothing but 0 is close to 0 while absolute is 0;
		   infinities are close to themselves only, a NaN to nothing. relative is 1e-9 by default,
		   1e-5 for float. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto isclose(const T a, const T b, const T relative = static_cast<T>(sizeof(T) == 4U ? 1e-5L : 1e-9L), const T absolute = T{0}) noexcept -> bool {

			if (a == b)
				return true;
			if (!ca::math::isfinite(a) || !ca::math::isfinite(b))
				return false;
			const T largest = ca::max(ca::math::fabs(a), ca::math::fabs(b));
			return ca::math::fabs(a - b) <= ca::max(relative * largest, absolute);
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_isclose_hpp
