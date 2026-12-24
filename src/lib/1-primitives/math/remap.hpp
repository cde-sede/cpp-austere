#ifndef ca_primitives_math_remap_hpp
#define ca_primitives_math_remap_hpp

#include "1-primitives/math/inverse_lerp.hpp"
#include "1-primitives/math/lerp.hpp"
#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- REMAP --------------------------------------------------------------

	namespace math {

		/* @DOC x carried from the range [a, b] to [c, d]: c at a, d at b, not clamped. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto remap(const T x, const T a, const T b, const T c, const T d) noexcept -> T {
			return ca::math::lerp(c, d, ca::math::inverse_lerp(a, b, x));
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_remap_hpp
