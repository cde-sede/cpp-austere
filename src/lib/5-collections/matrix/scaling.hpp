#ifndef ca_collections_matrix_scaling_hpp
#define ca_collections_matrix_scaling_hpp

#include "1-primitives/traits/is_floating_point.hpp"
#include "5-collections/matrix/vector.hpp"
#include "5-collections/matrix/matrix.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SCALING ------------------------------------------------------------

	namespace transform {

		/* @DOC The 4 by 4 matrix multiplying each axis by its factor. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto scaling(const ca::vector<T, 3U>& factors) noexcept -> ca::matrix<T, 4U, 4U> {

			const T* const by = factors.data();
			return ca::matrix<T, 4U, 4U>{
				by[0], 0, 0, 0,
				0, by[1], 0, 0,
				0, 0, by[2], 0,
				0, 0, 0, 1
			};
		}

	} // namespace transform

} // namespace ca

#endif // ca_collections_matrix_scaling_hpp
