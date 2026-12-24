#ifndef ca_collections_tls_crypto_table_hpp
#define ca_collections_tls_crypto_table_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/tls/cipher.hpp"
#include "5-collections/tls/crypto_state.hpp"
#include "5-collections/tls/group.hpp"
#include "5-collections/tls/private_key.hpp"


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
		   - _load_key, _free_key: a private key from DER (PKCS #8, SEC 1 or PKCS #1).
		   - _sign: signs content by the key's scheme (which does the hashing); returns the size, at most
		     512. */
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
		}; // struct crypto_table

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_crypto_table_hpp
