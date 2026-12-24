#ifndef ca_collections_matrix_perspective_hpp
#define ca_collections_matrix_perspective_hpp

#include "1-primitives/math/isfinite.hpp"
#include "1-primitives/math/pi.hpp"
#include "1-primitives/math/tan.hpp"
#include "1-primitives/traits/is_floating_point.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "5-collections/matrix/clip_space.hpp"
#include "5-collections/matrix/matrix.hpp"

#if ca_math_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PERSPECTIVE --------------------------------------------------------

	namespace transform {

		/* @DOC The projection of a camera looking down -z: field is the vertical angle of view in
		   radians, aspect the width over the height, near and far the distances of the clip planes.
		   Clip is the API drawn with: `perspective<ca::transform::clip_space::vulkan>(...)`; near
		   lands on its least depth, far on its greatest. Nothing unless 0 < field < pi, 0 < aspect and
		   0 < near < far, all finite. */
		template <ca::transform::clip_space Clip = ca::transform::clip_space::direct3d, typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] auto perspective(const T field, const T aspect, const T near, const T far) noexcept -> ca::optional<ca::matrix<T, 4U, 4U>> {

			if (!(field > T{0} && field < ca::math::pi<T> && aspect > T{0} && near > T{0} && near < far)
			 || !ca::math::isfinite(aspect) || !ca::math::isfinite(far))
				return ca::nullopt;
			const T scale = T{1} / ca::math::tan(field / T{2});
			constexpr bool centered = Clip == ca::transform::clip_space::opengl;
			const T height = Clip == ca::transform::clip_space::vulkan ? -scale : scale;
			const T depth = (centered ? far + near : far) / (near - far);
			const T offset = (centered ? T{2} * far : far) / (near - far) * near;
			return ca::matrix<T, 4U, 4U>{
				scale / aspect, 0, 0, 0,
				0, height, 0, 0,
				0, 0, depth, offset,
				0, 0, -1, 0
			};
		}

	} // namespace transform

} // namespace ca

#endif

#endif // ca_collections_matrix_perspective_hpp
