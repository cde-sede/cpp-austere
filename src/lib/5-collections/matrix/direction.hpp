#ifndef ca_collections_matrix_direction_hpp
#define ca_collections_matrix_direction_hpp

#include "1-primitives/traits/is_floating_point.hpp"
#include "5-collections/matrix/vector.hpp"
#include "5-collections/matrix/matrix.hpp"
#include "5-collections/matrix/matrix_order.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DIRECTION ----------------------------------------------------------

	namespace transform {

		/* @DOC The direction d (its fourth coordinate 0) through m: turned and scaled, never moved. */
		template <typename T, ca::matrix_order Order>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto direction(const ca::matrix<T, 4U, 4U, Order>& m, const ca::vector<T, 3U>& d) noexcept -> ca::vector<T, 3U> {

			const ca::vector<T, 4U> turned = m * ca::vector<T, 4U>{d[0], d[1], d[2], 0};
			return ca::vector<T, 3U>{turned[0], turned[1], turned[2]};
		}

	} // namespace transform

} // namespace ca

#endif // ca_collections_matrix_direction_hpp
