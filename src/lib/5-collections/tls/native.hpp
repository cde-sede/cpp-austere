#ifndef ca_collections_tls_native_hpp
#define ca_collections_tls_native_hpp

#include "5-collections/tls/crypto.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- NATIVE ---------------------------------------------------------

		/* @DOC The cryptography of ca::tls done by ca itself: no library is loaded, nothing of the
		   host is asked but its random source, its clock and the certificates it trusts, any
		   thread may use it. It does SHA-256, both
		   ciphers (AES-128-GCM by the CPU's instructions where ca knows them, x86-64 so far, and by
		   logic on words elsewhere), both key agreements (X25519, P-256), and loads keys on P-256
		   (PKCS #8 or SEC 1), Ed25519 keys (PKCS #8) and RSA keys of 2048 to 4096 bits (PKCS #8 or
		   PKCS #1) and signs with them. It judges the certificates of servers (X.509, RFC 5280: a
		   path to a root, names, validity at the time it is, what authorities allow) and
		   verifies what their keys signed: keys on P-256 and P-384, Ed25519 keys, RSA keys of
		   2048 to 4096 bits. The roots of the system are the certificates of the PEM file that
		   SSL_CERT_FILE names, else of the first there is of /etc/ssl/certs/ca-certificates.crt,
		   /etc/pki/tls/certs/ca-bundle.crt, /etc/ssl/ca-bundle.pem and /etc/ssl/cert.pem; none
		   without such a file. Revoked certificates are not told from others.

		   It hands keys of other kinds to the crypto it was made over; without one, those fail
		   with errc::not_supported, and what is not a key at all, or an RSA key whose fields do
		   not go together, with errc::invalid_argument. crypto() borrows it: it must not move
		   while credentials, roots or connections use it. Owns nothing.

		   The keys of the crypto it is made over must be at even addresses. */
		class native final {


			private:

				// -- private types ------------------------------------------

				using self = ca::tls::native;


				// -- private members ----------------------------------------

				ca::tls::crypto _rest;


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC Alone. */
				constexpr native(void) noexcept
				: _rest{} {
				}

				/* @DOC Over rest, which does what this one does not. */
				explicit constexpr native(const ca::tls::crypto& rest) noexcept
				: _rest{rest} {
				}


				// -- accessors ----------------------------------------------

				/* @DOC What ca::tls::credentials::make and ca::tls::roots::make take. */
				[[nodiscard]] auto crypto(void) noexcept -> ca::tls::crypto;

		}; // class native

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_native_hpp
