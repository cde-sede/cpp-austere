#ifndef ca_primitives_math_wrap_hpp
#define ca_primitives_math_wrap_hpp

#include "1-primitives/math/fmod.hpp"
#include "1-primitives/traits/is_floating_point.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- WRAP ---------------------------------------------------------------

	namespace math {

		/* @DOC x moved by whole widths of [low, high) into it: wrap(angle, -pi, pi), wrap(-1, 0, 360) is
		   359. NaN when x is infinite or the range empty. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] inline auto wrap(const T x, const T low, const T high) noexcept -> T {

			const T width = high - low;
			const T rest = ca::math::fmod(x - low, width);
			const T wrapped = low + (rest < T{0} ? rest + width : rest);
			return wrapped >= high ? low : wrapped;
		}

	} // namespace math

} // namespace ca

#endif

#endif // ca_primitives_math_wrap_hpp
