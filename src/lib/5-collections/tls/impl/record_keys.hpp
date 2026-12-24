#ifndef ca_collections_tls_impl_record_keys_hpp
#define ca_collections_tls_impl_record_keys_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/tls/cipher.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/tls/crypto_state.hpp"
#include "5-collections/tls/impl/secret.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- RECORD KEYS --------------------------------------------------------

	/* @DOC What protects the records of one direction: a key, a nonce and the count of records, all
	   from a traffic secret. Stays where it is made. */
	class record_keys final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::record_keys;


			// -- private members --------------------------------------------

			ca::tls::aead_state _state;
			ca::tls::impl::secret _secret;
			ca::u64 _count;
			ca::byte _nonce[12];
			ca::tls::cipher _cipher;
			bool _set;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC None yet. */
			record_keys(void) noexcept;

			record_keys(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			[[nodiscard]] auto is_set(void) const noexcept -> bool {
				return _set;
			}

			/* @DOC Records protected or opened since the key was set. */
			[[nodiscard]] auto count(void) const noexcept -> ca::u64 {
				return _count;
			}


			// -- methods ----------------------------------------------------

			/* @DOC Takes the keys of secret in place of those there were. */
			[[nodiscard]] auto set(const ca::tls::crypto& crypto, ca::tls::cipher cipher, const ca::tls::impl::secret& secret) noexcept -> ca::result<void>;

			/* @DOC The keys after a KeyUpdate. */
			[[nodiscard]] auto update(const ca::tls::crypto& crypto) noexcept -> ca::result<void>;

			/* @DOC Protects, opens the next record's text in place; tag is 16 bytes. */
			[[nodiscard]] auto seal(const ca::tls::crypto& crypto, ca::span<const ca::byte> header, ca::span<ca::byte> text, ca::span<ca::byte> tag) noexcept -> ca::result<void>;

			[[nodiscard]] auto open(const ca::tls::crypto& crypto, ca::span<const ca::byte> header, ca::span<ca::byte> text, ca::span<const ca::byte> tag) noexcept -> ca::result<void>;

			/* @DOC Forgets them. */
			auto wipe(const ca::tls::crypto& crypto) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			auto _next_nonce(ca::byte (&nonce)[12]) noexcept -> void;

	}; // class record_keys

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_record_keys_hpp
