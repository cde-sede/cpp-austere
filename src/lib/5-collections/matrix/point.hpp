#ifndef ca_collections_matrix_point_hpp
#define ca_collections_matrix_point_hpp

#include "1-primitives/traits/is_floating_point.hpp"
#include "5-collections/matrix/vector.hpp"
#include "5-collections/matrix/matrix.hpp"
#include "5-collections/matrix/matrix_order.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- POINT --------------------------------------------------------------

	namespace transform {

		/* @DOC The point p (its fourth coordinate 1) through m, divided by the fourth coordinate that
		   comes out: where a projection puts it. Not finite for a point in the plane of the eye. */
		template <typename T, ca::matrix_order Order>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto point(const ca::matrix<T, 4U, 4U, Order>& m, const ca::vector<T, 3U>& p) noexcept -> ca::vector<T, 3U> {

			const ca::vector<T, 4U> moved = m * ca::vector<T, 4U>{p[0], p[1], p[2], 1};
			return ca::vector<T, 3U>{moved[0], moved[1], moved[2]} / moved[3];
		}

	} // namespace transform

} // namespace ca

#endif // ca_collections_matrix_point_hpp
