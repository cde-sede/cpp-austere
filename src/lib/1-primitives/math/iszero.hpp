#ifndef ca_primitives_math_iszero_hpp
#define ca_primitives_math_iszero_hpp

#include "1-primitives/config/has_builtin.hpp"
#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ISZERO -------------------------------------------------------------

	namespace math {

		/* @DOC True when x is +0 or -0. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto iszero(const T x) noexcept -> bool {

#if ca_has_builtin(__builtin_iszero)
			return __builtin_iszero(x);
#else
			return x == T{0};
#endif
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_iszero_hpp
