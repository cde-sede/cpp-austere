#ifndef ca_collections_tls_private_key_hpp
#define ca_collections_tls_private_key_hpp

#include "5-collections/tls/signature_scheme.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- PRIVATE KEY ----------------------------------------------------

		/* @DOC A signing key held by an implementation of ca::tls::crypto, and how it signs. */
		struct private_key final {
				using self = ca::tls::private_key;

				void* _handle;
				ca::tls::signature_scheme _scheme;
		}; // struct private_key

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_private_key_hpp
