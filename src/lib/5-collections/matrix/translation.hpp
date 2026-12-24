#ifndef ca_collections_matrix_translation_hpp
#define ca_collections_matrix_translation_hpp

#include "1-primitives/traits/is_floating_point.hpp"
#include "5-collections/matrix/vector.hpp"
#include "5-collections/matrix/matrix.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TRANSLATION --------------------------------------------------------

	namespace transform {

		/* @DOC The 4 by 4 matrix moving points by offset; directions stay as they are. */
		template <typename T>
		requires ca::is_floating_point<T>
		[[nodiscard]] constexpr auto translation(const ca::vector<T, 3U>& offset) noexcept -> ca::matrix<T, 4U, 4U> {

			const T* const by = offset.data();
			return ca::matrix<T, 4U, 4U>{
				1, 0, 0, by[0],
				0, 1, 0, by[1],
				0, 0, 1, by[2],
				0, 0, 0, 1
			};
		}

	} // namespace transform

} // namespace ca

#endif // ca_collections_matrix_translation_hpp
