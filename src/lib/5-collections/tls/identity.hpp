#ifndef ca_collections_tls_identity_hpp
#define ca_collections_tls_identity_hpp

#include "1-primitives/integers/byte.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/tls/private_key.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- IDENTITY -------------------------------------------------------

		/* @DOC What a server proves itself with, borrowed from the ca::tls::credentials that made it:
		   the certificates, the key, and the cryptography. The default one holds nothing: no TLS. */
		class identity final {


			private:

				// -- private types ------------------------------------------

				using self = ca::tls::identity;


				// -- private members ----------------------------------------

				ca::tls::crypto _crypto;
				ca::tls::private_key _key;
				ca::span<const ca::byte> _certificates;


			public:

				// -- public lifecycle ---------------------------------------

				constexpr identity(void) noexcept
				: _crypto{}, _key{nullptr, ca::tls::signature_scheme::ecdsa_secp256r1_sha256}, _certificates{} {
				}

				/* @DOC certificates is the whole Certificate message to send. */
				constexpr identity(const ca::tls::crypto& crypto, const ca::tls::private_key& key, const ca::span<const ca::byte> certificates) noexcept
				: _crypto{crypto}, _key{key}, _certificates{certificates} {
				}


				// -- accessors ----------------------------------------------

				/* @DOC Whether it is one. */
				[[nodiscard]] constexpr auto holds(void) const noexcept -> bool {
					return _crypto.holds();
				}

				[[nodiscard]] constexpr auto crypto(void) const noexcept -> const ca::tls::crypto& {
					return _crypto;
				}

				[[nodiscard]] constexpr auto key(void) const noexcept -> const ca::tls::private_key& {
					return _key;
				}

				[[nodiscard]] constexpr auto certificates(void) const noexcept -> ca::span<const ca::byte> {
					return _certificates;
				}

		}; // class identity

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_identity_hpp
