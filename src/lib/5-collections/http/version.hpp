#ifndef ca_collections_http_version_hpp
#define ca_collections_http_version_hpp

#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- VERSION --------------------------------------------------------

		/* @DOC The protocol a request came by. Nothing a handler does depends on it. */
		enum class version : ca::u8 {
			http_1_0,
			http_1_1,
			http_2,
		};

	} // namespace http

} // namespace ca

#endif // ca_collections_http_version_hpp
