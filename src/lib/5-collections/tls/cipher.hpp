#ifndef ca_collections_tls_cipher_hpp
#define ca_collections_tls_cipher_hpp

#include "1-primitives/integers/u16.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- CIPHER ---------------------------------------------------------

		/* @DOC The record ciphers of TLS 1.3 offered, by their cipher suite code: both with SHA-256,
		   a 12-byte nonce and a 16-byte tag; keys of 16 and 32 bytes. */
		enum class cipher : ca::u16 {
			aes_128_gcm       = 0x1301U,
			chacha20_poly1305 = 0x1303U,
		};

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_cipher_hpp
