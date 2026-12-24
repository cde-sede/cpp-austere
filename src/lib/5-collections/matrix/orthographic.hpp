#ifndef ca_collections_matrix_orthographic_hpp
#define ca_collections_matrix_orthographic_hpp

#include "1-primitives/math/isfinite.hpp"
#include "1-primitives/traits/is_floating_point.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "5-collections/matrix/clip_space.hpp"
#include "5-collections/matrix/matrix.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ORTHOGRAPHIC -------------------------------------------------------

	namespace transform {

		/* @DOC The parallel projection of the box from (left, bottom, -near) to (right, top, -far) onto x
		   and y in [-1, 1] and the depths of Clip, the API drawn with, as perspective. Nothing when two opposite planes coincide or one is not finite. */
		template <ca::transform::clip_space Clip = ca::transform::clip_space::direct3d, typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto orthographic(const T left, const T right, const T bottom, const T top, const T near, const T far) noexcept -> ca::optional<ca::matrix<T, 4U, 4U>> {

			const T width = right - left;
			const T height = top - bottom;
			const T depth = far - near;
			if (width == T{0} || height == T{0} || depth == T{0}
			 || !ca::math::isfinite(width) || !ca::math::isfinite(height) || !ca::math::isfinite(depth))
				return ca::nullopt;
			constexpr bool centered = Clip == ca::transform::clip_space::opengl;
			const T up = Clip == ca::transform::clip_space::vulkan ? T{-1} : T{1};
			return ca::matrix<T, 4U, 4U>{
				T{2} / width, 0, 0, -(right + left) / width,
				0, up * T{2} / height, 0, -up * (top + bottom) / height,
				0, 0, (centered ? T{-2} : T{-1}) / depth, -(centered ? far + near : near) / depth,
				0, 0, 0, 1
			};
		}

	} // namespace transform

} // namespace ca

#endif // ca_collections_matrix_orthographic_hpp
