#ifndef ca_primitives_math_nextup_hpp
#define ca_primitives_math_nextup_hpp

#include "1-primitives/limits.hpp"
#include "1-primitives/math/nextafter.hpp"
#include "1-primitives/traits/is_floating_point.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- NEXTUP -------------------------------------------------------------

	namespace math {

		/* @DOC The least value above x; -0 above the largest negative number, +inf at +inf. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] inline auto nextup(const T x) noexcept -> T {
			return ca::math::nextafter(x, ca::limits<T>::infinity());
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_nextup_hpp
