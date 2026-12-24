#ifndef ca_collections_tls_crypto_state_hpp
#define ca_collections_tls_crypto_state_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- CRYPTO STATE ---------------------------------------------------

		/* @DOC N bytes an implementation of ca::tls::crypto keeps a running computation in: a type of
		   its own, or a pointer to one. */
		template <ca::usz N>
		struct crypto_state final {
				using self = ca::tls::crypto_state<N>;

				alignas(16) ca::byte _bytes[N];
		}; // struct crypto_state

		/* @DOC A SHA-256 under way; copying the bytes copies the computation. */
		using sha256_state = ca::tls::crypto_state<128U>;

		/* @DOC A cipher with its key set; stays where it was begun. */
		using aead_state = ca::tls::crypto_state<512U>;

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_crypto_state_hpp
