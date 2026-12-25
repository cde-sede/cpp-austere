#ifndef ca_collections_matrix_look_at_hpp
#define ca_collections_matrix_look_at_hpp

#include "1-primitives/traits/is_floating_point.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "5-collections/matrix/vector.hpp"
#include "5-collections/matrix/matrix.hpp"

#if ca_math_exact_available()


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- LOOK AT ------------------------------------------------------------

	namespace transform {

		/* @DOC The view matrix of a camera at eye facing target: it looks down -z, x to its right, y up
		   (right-handed). Nothing when eye is target or up is along the view. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] auto look_at(const ca::vector<T, 3U>& eye, const ca::vector<T, 3U>& target, const ca::vector<T, 3U>& up) noexcept -> ca::optional<ca::matrix<T, 4U, 4U>> {

			const auto forward = (target - eye).normalized();
			if (!forward)
				return ca::nullopt;
			const auto right = forward->cross(up).normalized();
			if (!right)
				return ca::nullopt;
			const ca::vector<T, 3U> f = *forward;
			const ca::vector<T, 3U> r = *right;
			const ca::vector<T, 3U> u = r.cross(f);
			return ca::matrix<T, 4U, 4U>{
				 r[0],  r[1],  r[2], -r.dot(eye),
				 u[0],  u[1],  u[2], -u.dot(eye),
				-f[0], -f[1], -f[2],  f.dot(eye),
				 0, 0, 0, 1
			};
		}

	} // namespace transform

} // namespace ca

#endif

#endif // ca_collections_matrix_look_at_hpp
