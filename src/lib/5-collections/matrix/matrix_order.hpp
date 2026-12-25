#ifndef ca_collections_matrix_matrix_order_hpp
#define ca_collections_matrix_matrix_order_hpp

#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- MATRIX ORDER -------------------------------------------------------

	/* @DOC How ca::matrix lays its elements in memory: columns one after the other (GLSL, Metal,
	   BLAS, Fortran) or rows (C arrays, numpy, HLSL's row_major). Only data() and speed show it. */
	enum class matrix_order : ca::u8 {
		column_major,
		row_major,
	};

} // namespace ca

#endif // ca_collections_matrix_matrix_order_hpp
