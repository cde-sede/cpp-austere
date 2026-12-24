#ifndef ca_primitives_math_fract_hpp
#define ca_primitives_math_fract_hpp

#include "1-primitives/limits.hpp"
#include "1-primitives/math/floor.hpp"
#include "1-primitives/traits/is_floating_point.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FRACT --------------------------------------------------------------

	namespace math {

		/* @DOC x - floor(x), always in [0, 1): what rounds up to 1 (a tiny negative x) is the number below
		   it. NaN for infinities. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] inline auto fract(const T x) noexcept -> T {

			const T rest = x - ca::math::floor(x);
			return rest >= T{1} ? T{1} - ca::limits<T>::epsilon() / T{2} : rest;
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_fract_hpp
