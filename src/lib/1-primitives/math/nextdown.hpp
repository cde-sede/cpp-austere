#ifndef ca_primitives_math_nextdown_hpp
#define ca_primitives_math_nextdown_hpp

#include "1-primitives/limits.hpp"
#include "1-primitives/math/nextafter.hpp"
#include "1-primitives/traits/is_floating_point.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- NEXTDOWN -----------------------------------------------------------

	namespace math {

		/* @DOC The greatest value below x; +0 below the smallest positive number, -inf at -inf. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] inline auto nextdown(const T x) noexcept -> T {
			return ca::math::nextafter(x, -ca::limits<T>::infinity());
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_nextdown_hpp
