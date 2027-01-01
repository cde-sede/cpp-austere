#ifndef ca_collections_tls_impl_aes128_gcm_hpp
#define ca_collections_tls_impl_aes128_gcm_hpp

#include "1-primitives/integers/byte.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/tls/impl/aes128.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- AES128 GCM ---------------------------------------------------------

	/* @DOC AES-128-GCM (NIST SP 800-38D) with a key set, for nonces of 12 bytes and tags of 16:
	   aes128 in counter mode, authenticated by ghash. */
	class aes128_gcm final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::aes128_gcm;


			// -- private members --------------------------------------------

			ca::tls::impl::aes128 _cipher;
			ca::byte _secret[16];
			bool _instructions;


		public:

			// -- methods ----------------------------------------------------

			/* @DOC Sets a key of 16 bytes; instructions as for aes128. */
			auto begin(ca::span<const ca::byte> key, bool instructions) noexcept -> void;

			/* @DOC Encrypts text in place and writes the tag of header and text. A nonce serves
			   once per key. */
			auto seal(ca::span<const ca::byte> nonce, ca::span<const ca::byte> header, ca::span<ca::byte> text, ca::span<ca::byte> tag) const noexcept -> void;

			/* @DOC Decrypts text in place when tag is that of header and text; false, text
			   untouched, when it is not. The comparison takes the same time either way. */
			[[nodiscard]] auto open(ca::span<const ca::byte> nonce, ca::span<const ca::byte> header, ca::span<ca::byte> text, ca::span<const ca::byte> tag) const noexcept -> bool;


		private:

			// -- private methods --------------------------------------------

			auto _run(ca::span<const ca::byte> nonce, ca::span<ca::byte> text) const noexcept -> void;

			auto _authenticate(ca::span<const ca::byte> nonce, ca::span<const ca::byte> header, ca::span<const ca::byte> text, ca::span<ca::byte> tag) const noexcept -> void;

	}; // class aes128_gcm

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_aes128_gcm_hpp
