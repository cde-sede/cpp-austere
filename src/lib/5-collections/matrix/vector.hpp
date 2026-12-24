#ifndef ca_collections_matrix_vector_hpp
#define ca_collections_matrix_vector_hpp

#include "1-primitives/integers/usz.hpp"
#include "5-collections/matrix/matrix.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- VECTOR -------------------------------------------------------------

	/* @DOC The vector of linear algebra: N numbers in a matrix of one column, so a matrix applies to
	   it by `m * v`, whatever the order of m. Adds [index], dot, length, normalized, and cross for
	   N = 3. Not std::vector: the growable array is ca::dynamic_array. */
	template <typename T, ca::usz N>
	using vector = ca::matrix<T, N, 1U>;

} // namespace ca

#endif // ca_collections_matrix_vector_hpp
