#ifndef ca_primitives_math_fpclassify_hpp
#define ca_primitives_math_fpclassify_hpp

#include "1-primitives/math/fp_category.hpp"
#include "1-primitives/traits/is_floating_point.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FPCLASSIFY ---------------------------------------------------------

	namespace math {

		/* @DOC The category of x: NaN, infinite, zero, subnormal or normal. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto fpclassify(const T x) noexcept -> ca::math::fp_category {

			using category = ca::math::fp_category;
			return static_cast<category>(__builtin_fpclassify(static_cast<int>(category::nan), static_cast<int>(category::infinite),
				static_cast<int>(category::normal), static_cast<int>(category::subnormal), static_cast<int>(category::zero), x));
		}

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_fpclassify_hpp
