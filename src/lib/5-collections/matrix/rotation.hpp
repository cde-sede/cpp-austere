#ifndef ca_collections_matrix_rotation_hpp
#define ca_collections_matrix_rotation_hpp

#include "1-primitives/math/cos.hpp"
#include "1-primitives/math/sin.hpp"
#include "1-primitives/traits/is_floating_point.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "5-collections/matrix/vector.hpp"
#include "5-collections/matrix/matrix.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ROTATION -----------------------------------------------------------

	namespace transform {

		/* @DOC The 4 by 4 matrix turning by angle radians around axis, of any length, counterclockwise
		   when it points at the viewer. Nothing when the axis has no direction (zero, not finite). */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] auto rotation(const ca::vector<T, 3U>& axis, const T angle) noexcept -> ca::optional<ca::matrix<T, 4U, 4U>> {

			const auto unit = axis.normalized();
			if (!unit)
				return ca::nullopt;
			const T x = (*unit)[0];
			const T y = (*unit)[1];
			const T z = (*unit)[2];
			const T s = ca::math::sin(angle);
			const T c = ca::math::cos(angle);
			const T k = T{1} - c;
			return ca::matrix<T, 4U, 4U>{
				k * x * x + c, k * x * y - s * z, k * x * z + s * y, 0,
				k * x * y + s * z, k * y * y + c, k * y * z - s * x, 0,
				k * x * z - s * y, k * y * z + s * x, k * z * z + c, 0,
				0, 0, 0, 1
			};
		}

	} // namespace transform

} // namespace ca

#endif

#endif // ca_collections_matrix_rotation_hpp
