#ifndef ca_collections_tls_crypto_table_hpp
#define ca_collections_tls_crypto_table_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/alert.hpp"
#include "5-collections/tls/cipher.hpp"
#include "5-collections/tls/crypto_state.hpp"
#include "5-collections/tls/group.hpp"
#include "5-collections/tls/private_key.hpp"
#include "5-collections/tls/signature_scheme.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- CRYPTO TABLE ---------------------------------------------------

		/* @DOC The cryptography TLS stands on, and all of it: whoever fills this table provides it, and
		   nothing else in ca knows how it is done. The first argument of each function is the provider
		   the table is paired with in a ca::tls::crypto. Sizes are those of the enums; a function is
		   only given spans of the right ones. Operations on secrets must take the same time whatever
		   the secret.
		   - _sha256_begin, _sha256_add, _sha256_end: SHA-256 into 32 bytes; end may be called on a copy.
		   - _aead_begin, _aead_end: sets a key in a state, and forgets it.
		   - _seal, _open: encrypts, decrypts text in place, with a 12-byte nonce and 16-byte tag; _open
		     fails, the text then worthless, unless tag is right.
		   - _agree: makes a new key pair, writes its public share and what it shares with peer's. Fails
		     for a peer share that is no valid point, or makes an all-zero secret.
		   - _load_key, _free_key: a private key from DER (PKCS #8, SEC 1 or PKCS #1). _free_key also
		     takes what _offer and _verify_chain gave.
		   - _sign: signs content by the key's scheme (which does the hashing); returns the size, at most
		     512.
		   Clients need the rest, servers do not:
		   - _offer, _complete: _agree in two steps, for the side that speaks first: makes a key pair and
		     writes its public share, then what it shares with peer's.
		   - _new_roots, _add_root, _free_roots: a set of trusted certificates, empty or, when the flag is
		     set, those the system trusts; adds one from DER.
		   - _verify_chain: whether the first certificate of a chain (DER) is one for a TLS server called
		     name, a host name or an IP address, never empty, valid now, and leads to a root by the
		     others. Returns its public key; fails with the alert that says why not.
		   - _verify: whether signature is content's by a key _verify_chain gave. Fails as well when the
		     key is not of the kind and size the scheme names. */
		struct crypto_table final {
				using self = ca::tls::crypto_table;

				auto (*_sha256_begin)(void*, ca::tls::sha256_state&) noexcept -> void;
				auto (*_sha256_add)(void*, ca::tls::sha256_state&, ca::span<const ca::byte>) noexcept -> void;
				auto (*_sha256_end)(void*, ca::tls::sha256_state&, ca::span<ca::byte>) noexcept -> void;
				auto (*_aead_begin)(void*, ca::tls::aead_state&, ca::tls::cipher, ca::span<const ca::byte>) noexcept -> ca::result<void>;
				auto (*_aead_end)(void*, ca::tls::aead_state&) noexcept -> void;
				auto (*_seal)(void*, ca::tls::aead_state&, ca::span<const ca::byte>, ca::span<const ca::byte>, ca::span<ca::byte>, ca::span<ca::byte>) noexcept -> ca::result<void>;
				auto (*_open)(void*, ca::tls::aead_state&, ca::span<const ca::byte>, ca::span<const ca::byte>, ca::span<ca::byte>, ca::span<const ca::byte>) noexcept -> ca::result<void>;
				auto (*_agree)(void*, ca::tls::group, ca::span<const ca::byte>, ca::span<ca::byte>, ca::span<ca::byte>) noexcept -> ca::result<void>;
				auto (*_load_key)(void*, ca::span<const ca::byte>) noexcept -> ca::result<ca::tls::private_key>;
				auto (*_free_key)(void*, void*) noexcept -> void;
				auto (*_sign)(void*, const ca::tls::private_key&, ca::span<const ca::byte>, ca::span<ca::byte>) noexcept -> ca::result<ca::usz>;
				auto (*_offer)(void*, ca::tls::group, ca::span<ca::byte>) noexcept -> ca::result<void*>;
				auto (*_complete)(void*, void*, ca::tls::group, ca::span<const ca::byte>, ca::span<ca::byte>) noexcept -> ca::result<void>;
				auto (*_new_roots)(void*, bool) noexcept -> ca::result<void*>;
				auto (*_add_root)(void*, void*, ca::span<const ca::byte>) noexcept -> ca::result<void>;
				auto (*_free_roots)(void*, void*) noexcept -> void;
				auto (*_verify_chain)(void*, void*, ca::borrowed_slice<const ca::span<const ca::byte>>, ca::sv::str) noexcept -> ca::result<void*, ca::tls::alert>;
				auto (*_verify)(void*, void*, ca::tls::signature_scheme, ca::span<const ca::byte>, ca::span<const ca::byte>) noexcept -> ca::result<void>;
		}; // struct crypto_table

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_crypto_table_hpp
