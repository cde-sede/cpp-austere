#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/tls/cipher.hpp"
#include "5-collections/tls/crypto_state.hpp"
#include "5-collections/tls/crypto_table.hpp"
#include "5-collections/tls/group.hpp"
#include "5-collections/tls/private_key.hpp"
#include "5-collections/tls/signature_scheme.hpp"
#include "6-resources/dl/foreign_call.hpp"
#include "6-resources/tls/openssl.hpp"


namespace {

	using functions = ca::tls::impl::openssl_functions;

	/* OpenSSL's numbers: EVP_CTRL_AEAD_*, EVP_PKEY_*, RSA_PKCS1_PSS_PADDING, RSA_PSS_SALTLEN_DIGEST. */
	constexpr int GET_TAG = 0x10;
	constexpr int SET_TAG = 0x11;
	constexpr int RSA = 6;
	constexpr int EC = 408;
	constexpr int X25519 = 1034;
	constexpr int ED25519 = 1087;
	constexpr int PSS_PADDING = 6;
	constexpr int SALT_AS_DIGEST = -1;

	template <typename F>
	[[nodiscard]] auto find(const ca::dl::foreign_library& library, const ca::sv::str name, F*& function) noexcept -> bool {

		const auto found = library.find_as<F>(name);
		function = found.value_or(nullptr);
		return function != nullptr;
	}

	[[nodiscard]] auto of(void* const provider) noexcept -> const functions& {
		return *static_cast<const functions*>(provider);
	}

	/* The error of a call that failed; libcrypto's own queue is emptied, nobody reads it. */
	[[nodiscard, gnu::cold]] auto refused(const functions& f) noexcept -> ca::failure<ca::error> {

		ca::dl::foreign_call(f._err_clear_error);
		return ca::failure{ca::errc::invalid_argument};
	}

	[[nodiscard]] auto context_of(const ca::tls::aead_state& state) noexcept -> void* {

		void* context = nullptr;
		ca::copy_bytes(&context, state._bytes, sizeof(context));
		return context;
	}


	// -- HASH ---------------------------------------------------------------

	auto sha256_begin(void* const provider, ca::tls::sha256_state& state) noexcept -> void {
		(void)ca::dl::foreign_call(of(provider)._sha256_init, state._bytes);
	}

	auto sha256_add(void* const provider, ca::tls::sha256_state& state, const ca::span<const ca::byte> bytes) noexcept -> void {
		(void)ca::dl::foreign_call(of(provider)._sha256_update, state._bytes, bytes.data(), bytes.size());
	}

	auto sha256_end(void* const provider, ca::tls::sha256_state& state, const ca::span<ca::byte> digest) noexcept -> void {
		(void)ca::dl::foreign_call(of(provider)._sha256_final, digest.data(), state._bytes);
	}


	// -- CIPHER -------------------------------------------------------------

	[[nodiscard]] auto aead_begin(void* const provider, ca::tls::aead_state& state, const ca::tls::cipher cipher, const ca::span<const ca::byte> key) noexcept -> ca::result<void> {

		const functions& f = of(provider);
		void* const context = ca::dl::foreign_call(f._evp_cipher_ctx_new);
		if (context == nullptr) [[unlikely]]
			return ca::failure{ca::errc::out_of_memory};
		const void* const kind = ca::dl::foreign_call(cipher == ca::tls::cipher::aes_128_gcm ? f._evp_aes_128_gcm : f._evp_chacha20_poly1305);
		if (ca::dl::foreign_call(f._evp_cipher_init_ex, context, kind, nullptr, key.data(), nullptr, 1) != 1) [[unlikely]] {
			ca::dl::foreign_call(f._evp_cipher_ctx_free, context);
			return refused(f);
		}
		ca::copy_bytes(state._bytes, &context, sizeof(context));
		return ca::result<void>{};
	}

	auto aead_end(void* const provider, ca::tls::aead_state& state) noexcept -> void {
		ca::dl::foreign_call(of(provider)._evp_cipher_ctx_free, context_of(state));
	}

	/* Runs header and text through the cipher; direction is 1 to encrypt, 0 to decrypt. */
	[[nodiscard]] auto run(const functions& f, void* const context, const int direction, const ca::span<const ca::byte> nonce, const ca::span<const ca::byte> header, const ca::span<ca::byte> text) noexcept -> bool {

		int size = 0;
		return ca::dl::foreign_call(f._evp_cipher_init_ex, context, nullptr, nullptr, nullptr, nonce.data(), direction) == 1
			&& ca::dl::foreign_call(f._evp_cipher_update, context, nullptr, &size, header.data(), static_cast<int>(header.size())) == 1
			&& ca::dl::foreign_call(f._evp_cipher_update, context, text.data(), &size, text.data(), static_cast<int>(text.size())) == 1;
	}

	[[nodiscard]] auto seal(void* const provider, ca::tls::aead_state& state, const ca::span<const ca::byte> nonce, const ca::span<const ca::byte> header, const ca::span<ca::byte> text, const ca::span<ca::byte> tag) noexcept -> ca::result<void> {

		const functions& f = of(provider);
		void* const context = context_of(state);
		ca::byte none[16];
		int size = 0;
		const bool done = run(f, context, 1, nonce, header, text) && ca::dl::foreign_call(f._evp_cipher_final_ex, context, none, &size) == 1
			&& ca::dl::foreign_call(f._evp_cipher_ctx_ctrl, context, GET_TAG, static_cast<int>(tag.size()), tag.data()) == 1;
		return done ? ca::result<void>{} : ca::result<void>{refused(f)};
	}

	[[nodiscard]] auto open(void* const provider, ca::tls::aead_state& state, const ca::span<const ca::byte> nonce, const ca::span<const ca::byte> header, const ca::span<ca::byte> text, const ca::span<const ca::byte> tag) noexcept -> ca::result<void> {

		const functions& f = of(provider);
		void* const context = context_of(state);
		ca::byte none[16];
		ca::byte expected[16];
		ca::copy_bytes(expected, tag.data(), sizeof(expected));
		int size = 0;
		const bool done = run(f, context, 0, nonce, header, text) && ca::dl::foreign_call(f._evp_cipher_ctx_ctrl, context, SET_TAG, static_cast<int>(sizeof(expected)), expected) == 1
			&& ca::dl::foreign_call(f._evp_cipher_final_ex, context, none, &size) == 1;
		return done ? ca::result<void>{} : ca::result<void>{refused(f)};
	}


	// -- KEY EXCHANGE -------------------------------------------------------

	/* peer's share as a key; null when it is no valid one. */
	[[nodiscard]] auto peer_key(const functions& f, const void* const own, const ca::tls::group group, const ca::span<const ca::byte> peer) noexcept -> void* {

		if (group == ca::tls::group::x25519)
			return ca::dl::foreign_call(f._evp_pkey_new_raw_public_key, X25519, nullptr, peer.data(), peer.size());
		void* const key = ca::dl::foreign_call(f._evp_pkey_new);
		if (key == nullptr) [[unlikely]]
			return nullptr;
		if (ca::dl::foreign_call(f._evp_pkey_copy_parameters, key, own) == 1 && ca::dl::foreign_call(f._evp_pkey_set1_encoded_public_key, key, peer.data(), peer.size()) == 1)
			return key;
		ca::dl::foreign_call(f._evp_pkey_free, key);
		return nullptr;
	}

	[[nodiscard]] auto put_share(const functions& f, void* const own, const ca::span<ca::byte> share) noexcept -> bool {

		ca::byte* encoded = nullptr;
		const ca::usz size = ca::dl::foreign_call(f._evp_pkey_get1_encoded_public_key, own, &encoded);
		if (size == share.size())
			ca::copy_bytes(share.data(), encoded, size);
		ca::dl::foreign_call(f._crypto_free, encoded, "", 0);
		return size == share.size();
	}

	[[nodiscard]] auto derive(const functions& f, void* const own, void* const peer, const ca::span<ca::byte> secret) noexcept -> bool {

		void* const context = ca::dl::foreign_call(f._evp_pkey_ctx_new, own, nullptr);
		ca::usz size = secret.size();
		const bool done = context != nullptr && ca::dl::foreign_call(f._evp_pkey_derive_init, context) == 1 && ca::dl::foreign_call(f._evp_pkey_derive_set_peer, context, peer) == 1
			&& ca::dl::foreign_call(f._evp_pkey_derive, context, secret.data(), &size) == 1 && size == secret.size();
		ca::dl::foreign_call(f._evp_pkey_ctx_free, context);
		return done;
	}

	[[nodiscard]] auto agree(void* const provider, const ca::tls::group group, const ca::span<const ca::byte> peer, const ca::span<ca::byte> share, const ca::span<ca::byte> secret) noexcept -> ca::result<void> {

		const functions& f = of(provider);
		void* const own = group == ca::tls::group::x25519
			? ca::dl::foreign_call(f._evp_pkey_q_keygen, nullptr, nullptr, "X25519")
			: ca::dl::foreign_call(f._evp_pkey_q_keygen, nullptr, nullptr, "EC", "P-256");
		if (own == nullptr) [[unlikely]]
			return refused(f);
		void* const theirs = peer_key(f, own, group, peer);
		const bool done = theirs != nullptr && put_share(f, own, share) && derive(f, own, theirs, secret);
		ca::dl::foreign_call(f._evp_pkey_free, theirs);
		ca::dl::foreign_call(f._evp_pkey_free, own);
		return done ? ca::result<void>{} : ca::result<void>{refused(f)};
	}


	// -- SIGNATURE ----------------------------------------------------------

	/* How key signs; false for a key TLS 1.3 has no use of here. */
	[[nodiscard]] auto scheme_of(const functions& f, const void* const key, ca::tls::signature_scheme& scheme) noexcept -> bool {

		const int size = ca::dl::foreign_call(f._evp_pkey_get_bits, key);
		switch (ca::dl::foreign_call(f._evp_pkey_get_base_id, key)) {
		case RSA:
			scheme = ca::tls::signature_scheme::rsa_pss_rsae_sha256;
			return size >= 2048 && size <= 4096;
		case ED25519:
			scheme = ca::tls::signature_scheme::ed25519;
			return true;
		case EC: {
			char name[32] = {};
			ca::usz length = 0U;
			scheme = ca::tls::signature_scheme::ecdsa_secp256r1_sha256;
			return ca::dl::foreign_call(f._evp_pkey_get_group_name, key, name, sizeof(name), &length) == 1 && ca::sv::str{name} == ca::sv::str{"prime256v1"};
		}
		default:
			return false;
		}
	}

	[[nodiscard]] auto load_key(void* const provider, const ca::span<const ca::byte> der) noexcept -> ca::result<ca::tls::private_key> {

		const functions& f = of(provider);
		const ca::byte* at = der.data();
		ca::tls::private_key key{ca::dl::foreign_call(f._d2i_auto_private_key, nullptr, &at, static_cast<long>(der.size())), ca::tls::signature_scheme::ed25519};
		if (key._handle == nullptr)
			return refused(f);
		if (scheme_of(f, key._handle, key._scheme))
			return key;
		ca::dl::foreign_call(f._evp_pkey_free, key._handle);
		return refused(f);
	}

	auto free_key(void* const provider, void* const handle) noexcept -> void {
		ca::dl::foreign_call(of(provider)._evp_pkey_free, handle);
	}

	[[nodiscard]] auto sign(void* const provider, const ca::tls::private_key& key, const ca::span<const ca::byte> content, const ca::span<ca::byte> signature) noexcept -> ca::result<ca::usz> {

		const functions& f = of(provider);
		void* const context = ca::dl::foreign_call(f._evp_md_ctx_new);
		if (context == nullptr) [[unlikely]]
			return ca::failure{ca::errc::out_of_memory};
		const bool hashes = key._scheme != ca::tls::signature_scheme::ed25519;
		void* options = nullptr;
		ca::usz size = signature.size();
		bool done = ca::dl::foreign_call(f._evp_digest_sign_init, context, &options, hashes ? ca::dl::foreign_call(f._evp_sha256) : nullptr, nullptr, key._handle) == 1;
		if (done && key._scheme == ca::tls::signature_scheme::rsa_pss_rsae_sha256)
			done = ca::dl::foreign_call(f._evp_pkey_ctx_set_rsa_padding, options, PSS_PADDING) == 1 && ca::dl::foreign_call(f._evp_pkey_ctx_set_rsa_pss_saltlen, options, SALT_AS_DIGEST) == 1;
		done = done && ca::dl::foreign_call(f._evp_digest_sign, context, signature.data(), &size, content.data(), content.size()) == 1;
		ca::dl::foreign_call(f._evp_md_ctx_free, context);
		if (!done) [[unlikely]]
			return refused(f);
		return size;
	}

	constexpr ca::tls::crypto_table TABLE{sha256_begin, sha256_add, sha256_end, aead_begin, aead_end, seal, open, agree, load_key, free_key, sign};

} // namespace


ca::tls::openssl::openssl(ca::dl::foreign_library&& library, const ca::tls::impl::openssl_functions& functions) noexcept
: _library{ca::move(library)}, _functions{functions} {
}

[[nodiscard]] auto ca::tls::openssl::make(void) noexcept -> ca::result<self, ca::report<>> {

	auto opened = ca::dl::foreign_library::make("libcrypto.so.3");
	if (!opened)
		return ca::failure{ca::move(opened).error()};
	ca::dl::foreign_library& library = *opened;
	ca::tls::impl::openssl_functions functions{};
	bool found = true;
	found = find(library, "SHA256_Init", functions._sha256_init) && found;
	found = find(library, "SHA256_Update", functions._sha256_update) && found;
	found = find(library, "SHA256_Final", functions._sha256_final) && found;
	found = find(library, "EVP_CIPHER_CTX_new", functions._evp_cipher_ctx_new) && found;
	found = find(library, "EVP_CIPHER_CTX_free", functions._evp_cipher_ctx_free) && found;
	found = find(library, "EVP_CIPHER_CTX_ctrl", functions._evp_cipher_ctx_ctrl) && found;
	found = find(library, "EVP_aes_128_gcm", functions._evp_aes_128_gcm) && found;
	found = find(library, "EVP_chacha20_poly1305", functions._evp_chacha20_poly1305) && found;
	found = find(library, "EVP_CipherInit_ex", functions._evp_cipher_init_ex) && found;
	found = find(library, "EVP_CipherUpdate", functions._evp_cipher_update) && found;
	found = find(library, "EVP_CipherFinal_ex", functions._evp_cipher_final_ex) && found;
	found = find(library, "EVP_PKEY_Q_keygen", functions._evp_pkey_q_keygen) && found;
	found = find(library, "EVP_PKEY_new", functions._evp_pkey_new) && found;
	found = find(library, "EVP_PKEY_free", functions._evp_pkey_free) && found;
	found = find(library, "EVP_PKEY_copy_parameters", functions._evp_pkey_copy_parameters) && found;
	found = find(library, "EVP_PKEY_set1_encoded_public_key", functions._evp_pkey_set1_encoded_public_key) && found;
	found = find(library, "EVP_PKEY_get1_encoded_public_key", functions._evp_pkey_get1_encoded_public_key) && found;
	found = find(library, "EVP_PKEY_new_raw_public_key", functions._evp_pkey_new_raw_public_key) && found;
	found = find(library, "EVP_PKEY_get_base_id", functions._evp_pkey_get_base_id) && found;
	found = find(library, "EVP_PKEY_get_bits", functions._evp_pkey_get_bits) && found;
	found = find(library, "EVP_PKEY_get_group_name", functions._evp_pkey_get_group_name) && found;
	found = find(library, "EVP_PKEY_CTX_new", functions._evp_pkey_ctx_new) && found;
	found = find(library, "EVP_PKEY_CTX_free", functions._evp_pkey_ctx_free) && found;
	found = find(library, "EVP_PKEY_derive_init", functions._evp_pkey_derive_init) && found;
	found = find(library, "EVP_PKEY_derive_set_peer", functions._evp_pkey_derive_set_peer) && found;
	found = find(library, "EVP_PKEY_derive", functions._evp_pkey_derive) && found;
	found = find(library, "EVP_PKEY_CTX_set_rsa_padding", functions._evp_pkey_ctx_set_rsa_padding) && found;
	found = find(library, "EVP_PKEY_CTX_set_rsa_pss_saltlen", functions._evp_pkey_ctx_set_rsa_pss_saltlen) && found;
	found = find(library, "d2i_AutoPrivateKey", functions._d2i_auto_private_key) && found;
	found = find(library, "EVP_MD_CTX_new", functions._evp_md_ctx_new) && found;
	found = find(library, "EVP_MD_CTX_free", functions._evp_md_ctx_free) && found;
	found = find(library, "EVP_sha256", functions._evp_sha256) && found;
	found = find(library, "EVP_DigestSignInit", functions._evp_digest_sign_init) && found;
	found = find(library, "EVP_DigestSign", functions._evp_digest_sign) && found;
	found = find(library, "CRYPTO_free", functions._crypto_free) && found;
	found = find(library, "ERR_clear_error", functions._err_clear_error) && found;
	if (found) [[likely]]
		return self{ca::move(library), functions};
	(void)library.cleanup();
	return ca::failure{ca::report<>{ca::errc::not_supported}};
}

[[nodiscard]] auto ca::tls::openssl::crypto(void) noexcept -> ca::tls::crypto {
	return ca::tls::crypto{TABLE, &_functions};
}

[[nodiscard]] auto ca::tls::openssl::cleanup(void) noexcept -> ca::result<void> {
	return _library.cleanup();
}
