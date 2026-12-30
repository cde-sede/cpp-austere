#ifndef ca_collections_tls_signature_scheme_hpp
#define ca_collections_tls_signature_scheme_hpp

#include "1-primitives/integers/u16.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- SIGNATURE SCHEME -----------------------------------------------

		/* @DOC How a server's key signs, by its code: an EC key on P-256 or P-384, an RSA key, an
		   Ed25519 key. Clients take all four; servers here have no use of P-384 yet. */
		enum class signature_scheme : ca::u16 {
			ecdsa_secp256r1_sha256 = 0x0403U,
			ecdsa_secp384r1_sha384 = 0x0503U,
			rsa_pss_rsae_sha256    = 0x0804U,
			ed25519                = 0x0807U,
		};

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_signature_scheme_hpp
