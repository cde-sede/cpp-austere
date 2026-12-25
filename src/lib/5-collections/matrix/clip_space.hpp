#ifndef ca_collections_matrix_clip_space_hpp
#define ca_collections_matrix_clip_space_hpp

#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- CLIP SPACE ---------------------------------------------------------

	namespace transform {

		/* @DOC What a graphics API expects of a projection, x to the right in all: direct3d (Metal
		   and WebGPU too) has y up and depth from 0 to 1, opengl y up and depth from -1 to 1,
		   vulkan y down and depth from 0 to 1. */
		enum class clip_space : ca::u8 {
			direct3d,
			opengl,
			vulkan,
		};

	} // namespace transform

} // namespace ca

#endif // ca_collections_matrix_clip_space_hpp
