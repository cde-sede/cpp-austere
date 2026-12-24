#ifndef ca_collections_tls_crypto_hpp
#define ca_collections_tls_crypto_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/tls/cipher.hpp"
#include "5-collections/tls/crypto_state.hpp"
#include "5-collections/tls/crypto_table.hpp"
#include "5-collections/tls/group.hpp"
#include "5-collections/tls/private_key.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- CRYPTO ---------------------------------------------------------

		/* @DOC An implementation of the cryptography, borrowed: a crypto_table and the provider its
		   functions work with, which may be null when they need none. Two words, copied freely; both
		   outlive what uses it. */
		class crypto final {


			private:

				// -- private types ------------------------------------------

				using self = ca::tls::crypto;


				// -- private members ----------------------------------------

				const ca::tls::crypto_table* _table;
				void* _provider;


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC None: nothing may be called. */
				constexpr crypto(void) noexcept
				: _table{nullptr}, _provider{nullptr} {
				}

				constexpr crypto(const ca::tls::crypto_table& table, void* const provider) noexcept
				: _table{&table}, _provider{provider} {
				}


				// -- accessors ----------------------------------------------

				/* @DOC Whether there is one. */
				[[nodiscard]] constexpr auto holds(void) const noexcept -> bool {
					return _table != nullptr;
				}


				// -- methods ------------------------------------------------

				/* @DOC The functions of crypto_table. */
				auto sha256_begin(ca::tls::sha256_state& state) const noexcept -> void {
					_table->_sha256_begin(_provider, state);
				}

				auto sha256_add(ca::tls::sha256_state& state, const ca::span<const ca::byte> bytes) const noexcept -> void {
					_table->_sha256_add(_provider, state, bytes);
				}

				auto sha256_end(ca::tls::sha256_state& state, const ca::span<ca::byte> digest) const noexcept -> void {
					_table->_sha256_end(_provider, state, digest);
				}

				[[nodiscard]] auto aead_begin(ca::tls::aead_state& state, const ca::tls::cipher cipher, const ca::span<const ca::byte> key) const noexcept -> ca::result<void> {
					return _table->_aead_begin(_provider, state, cipher, key);
				}

				auto aead_end(ca::tls::aead_state& state) const noexcept -> void {
					_table->_aead_end(_provider, state);
				}

				[[nodiscard]] auto seal(ca::tls::aead_state& state, const ca::span<const ca::byte> nonce, const ca::span<const ca::byte> header, const ca::span<ca::byte> text, const ca::span<ca::byte> tag) const noexcept -> ca::result<void> {
					return _table->_seal(_provider, state, nonce, header, text, tag);
				}

				[[nodiscard]] auto open(ca::tls::aead_state& state, const ca::span<const ca::byte> nonce, const ca::span<const ca::byte> header, const ca::span<ca::byte> text, const ca::span<const ca::byte> tag) const noexcept -> ca::result<void> {
					return _table->_open(_provider, state, nonce, header, text, tag);
				}

				[[nodiscard]] auto agree(const ca::tls::group group, const ca::span<const ca::byte> peer, const ca::span<ca::byte> share, const ca::span<ca::byte> secret) const noexcept -> ca::result<void> {
					return _table->_agree(_provider, group, peer, share, secret);
				}

				[[nodiscard]] auto load_key(const ca::span<const ca::byte> der) const noexcept -> ca::result<ca::tls::private_key> {
					return _table->_load_key(_provider, der);
				}

				auto free_key(const ca::tls::private_key& key) const noexcept -> void {
					_table->_free_key(_provider, key._handle);
				}

				[[nodiscard]] auto sign(const ca::tls::private_key& key, const ca::span<const ca::byte> content, const ca::span<ca::byte> signature) const noexcept -> ca::result<ca::usz> {
					return _table->_sign(_provider, key, content, signature);
				}

		}; // class crypto

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_crypto_hpp
