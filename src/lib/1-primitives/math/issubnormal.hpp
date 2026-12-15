#ifndef ca_primitives_math_issubnormal_hpp
#define ca_primitives_math_issubnormal_hpp

#include "1-primitives/config/has_builtin.hpp"
#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISSUBNORMAL --------------------------------------------------------

	namespace math {

		/* @DOC True when x is subnormal: not zero, smaller in magnitude than the smallest normal. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto issubnormal(const T x) noexcept -> bool {

#if ca_has_builtin(__builtin_issubnormal)
			return __builtin_issubnormal(x);
#else
			return __builtin_isfinite(x) && !__builtin_isnormal(x) && x != T{0};
#endif
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_issubnormal_hpp
