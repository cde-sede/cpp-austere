#ifndef ca_primitives_math_lerp_hpp
#define ca_primitives_math_lerp_hpp

#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LERP ---------------------------------------------------------------

	namespace math {

		/* @DOC a + t (b - a): a at t = 0, b at t = 1, both exactly, and beyond them for t outside [0, 1].
		   Never decreasing in t when a < b, constant when a == b, as std::lerp. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto lerp(const T a, const T b, const T t) noexcept -> T {

			if ((a <= T{0} && b >= T{0}) || (a >= T{0} && b <= T{0}))
				return t * b + (T{1} - t) * a;
			if (t == T{1})
				return b;
			const T x = a + t * (b - a);
			if ((t > T{1}) == (b > a))
				return b < x ? x : b;
			return x < b ? x : b;
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_lerp_hpp
