#ifndef ca_collections_tls_group_hpp
#define ca_collections_tls_group_hpp

#include "1-primitives/integers/u16.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- GROUP ----------------------------------------------------------

		/* @DOC The key exchanges offered, by their code: public shares of 32 bytes for x25519, of 65
		   for secp256r1 (an uncompressed point); shared secrets of 32 for both. */
		enum class group : ca::u16 {
			secp256r1 = 23U,
			x25519    = 29U,
		};

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_group_hpp
