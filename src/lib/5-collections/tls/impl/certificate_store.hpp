#ifndef ca_collections_tls_impl_certificate_store_hpp
#define ca_collections_tls_impl_certificate_store_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/alert.hpp"
#include "5-collections/tls/impl/certificate.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- CERTIFICATE STORE --------------------------------------------------

	/* @DOC The certificates that are trusted, each a copy on the heap, and the judgment of a chain
	   a server sent by them (RFC 5280 6, for a server of TLS).

	   A path is looked for from the first certificate of the chain, the server's, to one of the
	   store: each certificate signed by the key of the next, whose subject is its issuer, the next
	   being one of the store or another of the chain. A certificate of the store ends a path
	   whatever it is, an authority that signed itself or not, the server's own included. Then the
	   path is judged: every certificate under the last an authority allowed to sign certificates
	   (basicConstraints, keyUsage), no more of them under one than it allows, each for servers
	   when it says what it is for, the server's for name and for signing; the names within what
	   every authority constrains them to; nothing marked critical that is not known here; and
	   all of them valid at the time given. Revocation is not looked up.

	   Signatures are ECDSA on P-256 and P-384, RSASSA-PKCS1-v1_5 with keys of 2048 to 4096 bits,
	   both with SHA-256, SHA-384 or SHA-512, and Ed25519. */
	class certificate_store final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::certificate_store;

			struct node final {
					using self = ca::tls::impl::certificate_store::node;

					node* _next;
					ca::usz _size;
					ca::tls::impl::certificate _certificate;
			}; // struct node

			struct path;


			// -- private members --------------------------------------------

			node* _first;


		public:

			// -- public lifecycle -------------------------------------------

			constexpr certificate_store(void) noexcept
			: _first{nullptr} {
			}

			certificate_store(const self&) = delete;

			~certificate_store(void) noexcept = default;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- methods ----------------------------------------------------

			/* @DOC Trusts a certificate, DER. errc::invalid_argument for what is not one. */
			[[nodiscard]] auto add(ca::span<const ca::byte> der) noexcept -> ca::result<void>;

			/* @DOC Forgets them all. */
			auto end(void) noexcept -> void;

			/* @DOC Judges chain, the server's certificate first, for a server called name at the time
			   now, in seconds since 1970; leaf is then the server's certificate, read from chain's
			   bytes. alert::unknown_ca when no path leads to the store, alert::certificate_expired
			   for one that does with a certificate not valid now, alert::bad_certificate for the
			   rest: a chain that is empty, over 40 certificates or not well made, a name that is
			   not the server's, a path refused for what its certificates are. */
			[[nodiscard]] auto judge(ca::borrowed_slice<const ca::span<const ca::byte>> chain, ca::sv::str name, ca::i64 now, ca::tls::impl::certificate& leaf) const noexcept -> ca::result<void, ca::tls::alert>;


		private:

			// -- private methods --------------------------------------------

			/* Whether a path that ends at the last of found can be led to the store and is then
			   judged good; why keeps the judgment of the first that is led there and is not. */
			[[nodiscard]] auto _extend(path& found, ca::sv::str name, ca::i64 now, ca::tls::alert& why) const noexcept -> bool;

	}; // class certificate_store

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_certificate_store_hpp
