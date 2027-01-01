// The host's libcrypto (OpenSSL 3) as a ca::tls::crypto: what ca::tls::native is held against
// (tests/tls_crypto.cpp). It was the cryptography of ca::tls before ca had its own, and is kept
// here as an oracle only: nothing of the library uses it.
//
// It is loaded with ca::dl::foreign_library when made: the tests do not link against it and build
// without its headers. In a program without libc it brings the host's libc in, and only the thread
// that made it may use it. Its certificates are judged as a server's (subjectAltName only, whole
// label wildcards, security level 2), and the roots of the system are those of its default paths.
#ifndef ca_tests_tls_openssl_hpp
#define ca_tests_tls_openssl_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/tls/alert.hpp"
#include "5-collections/tls/cipher.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/tls/crypto_state.hpp"
#include "5-collections/tls/crypto_table.hpp"
#include "5-collections/tls/group.hpp"
#include "5-collections/tls/impl/server_name.hpp"
#include "5-collections/tls/private_key.hpp"
#include "5-collections/tls/signature_scheme.hpp"
#include "5-collections/trace/report.hpp"
#include "6-resources/dl/foreign_call.hpp"
#include "6-resources/dl/foreign_library.hpp"

namespace tls_test {

	/* The functions of libcrypto used, OpenSSL 3's, by the names they have there in lower case. */
	struct openssl_functions final {
			using self = tls_test::openssl_functions;

			int (*_sha256_init)(void*);
			int (*_sha256_update)(void*, const void*, ca::usz);
			int (*_sha256_final)(ca::byte*, void*);
			void* (*_evp_cipher_ctx_new)(void);
			void (*_evp_cipher_ctx_free)(void*);
			int (*_evp_cipher_ctx_ctrl)(void*, int, int, void*);
			const void* (*_evp_aes_128_gcm)(void);
			const void* (*_evp_chacha20_poly1305)(void);
			int (*_evp_cipher_init_ex)(void*, const void*, void*, const ca::byte*, const ca::byte*, int);
			int (*_evp_cipher_update)(void*, ca::byte*, int*, const ca::byte*, int);
			int (*_evp_cipher_final_ex)(void*, ca::byte*, int*);
			void* (*_evp_pkey_q_keygen)(void*, const char*, const char*, ...);
			void* (*_evp_pkey_new)(void);
			void (*_evp_pkey_free)(void*);
			int (*_evp_pkey_copy_parameters)(void*, const void*);
			int (*_evp_pkey_set1_encoded_public_key)(void*, const ca::byte*, ca::usz);
			ca::usz (*_evp_pkey_get1_encoded_public_key)(void*, ca::byte**);
			void* (*_evp_pkey_new_raw_public_key)(int, void*, const ca::byte*, ca::usz);
			int (*_evp_pkey_get_base_id)(const void*);
			int (*_evp_pkey_get_bits)(const void*);
			int (*_evp_pkey_get_group_name)(const void*, char*, ca::usz, ca::usz*);
			void* (*_evp_pkey_ctx_new)(void*, void*);
			void (*_evp_pkey_ctx_free)(void*);
			int (*_evp_pkey_derive_init)(void*);
			int (*_evp_pkey_derive_set_peer)(void*, void*);
			int (*_evp_pkey_derive)(void*, ca::byte*, ca::usz*);
			int (*_evp_pkey_ctx_set_rsa_padding)(void*, int);
			int (*_evp_pkey_ctx_set_rsa_pss_saltlen)(void*, int);
			void* (*_d2i_auto_private_key)(void**, const ca::byte**, long);
			void* (*_evp_md_ctx_new)(void);
			void (*_evp_md_ctx_free)(void*);
			const void* (*_evp_sha256)(void);
			int (*_evp_digest_sign_init)(void*, void**, const void*, void*, void*);
			int (*_evp_digest_sign)(void*, ca::byte*, ca::usz*, const ca::byte*, ca::usz);
			const void* (*_evp_sha384)(void);
			int (*_evp_digest_verify_init)(void*, void**, const void*, void*, void*);
			int (*_evp_digest_verify)(void*, const ca::byte*, ca::usz, const ca::byte*, ca::usz);
			void* (*_d2i_x509)(void**, const ca::byte**, long);
			void (*_x509_free)(void*);
			void* (*_x509_get_pubkey)(void*);
			void* (*_x509_store_new)(void);
			void (*_x509_store_free)(void*);
			int (*_x509_store_add_cert)(void*, void*);
			int (*_x509_store_set_default_paths)(void*);
			void* (*_x509_store_ctx_new)(void);
			void (*_x509_store_ctx_free)(void*);
			int (*_x509_store_ctx_init)(void*, void*, void*, void*);
			int (*_x509_store_ctx_set_default)(void*, const char*);
			void* (*_x509_store_ctx_get0_param)(const void*);
			int (*_x509_store_ctx_get_error)(const void*);
			int (*_x509_verify_cert)(void*);
			void (*_x509_verify_param_set_auth_level)(void*, int);
			void (*_x509_verify_param_set_hostflags)(void*, unsigned int);
			int (*_x509_verify_param_set1_host)(void*, const char*, ca::usz);
			int (*_x509_verify_param_set1_ip_asc)(void*, const char*);
			void* (*_openssl_sk_new_null)(void);
			int (*_openssl_sk_push)(void*, const void*);
			void (*_openssl_sk_pop_free)(void*, void (*)(void*));
			void (*_crypto_free)(void*, const char*, int);
			void (*_err_clear_error)(void);
	}; // struct openssl_functions

	/* crypto() borrows it: it must neither move nor be cleaned up while credentials or connections
	   use it. */
	class openssl final {


		private:

			// -- private types ------------------------------------------

			using self = tls_test::openssl;


			// -- private members ----------------------------------------

			ca::dl::foreign_library _library;
			tls_test::openssl_functions _functions;


			// -- private lifecycle --------------------------------------

			openssl(ca::dl::foreign_library&& library, const tls_test::openssl_functions& functions) noexcept;


		public:

			// -- public lifecycle ---------------------------------------

			openssl(const self&) = delete;

			openssl(self&& other) noexcept = default;

			/* Loads libcrypto.so.3. Fails as dl::foreign_library::make does when there is none;
			   errc::not_supported when it lacks a function. */
			[[nodiscard]] static auto make(void) noexcept -> ca::result<self, ca::report<>>;


			// -- assignment operators -----------------------------------

			auto operator=(const self&) -> self& = delete;

			auto operator=(self&&) -> self& = delete;


			// -- accessors ----------------------------------------------

			/* What ca::tls::credentials::make takes. */
			[[nodiscard]] auto crypto(void) noexcept -> ca::tls::crypto;


			// -- cleanup ------------------------------------------------

			/* Gives the library back. */
			[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void>;

	}; // class openssl

} // namespace tls_test


namespace tls_test::of_openssl {

	using functions = tls_test::openssl_functions;

	/* OpenSSL's numbers: EVP_CTRL_AEAD_*, EVP_PKEY_*, RSA_PKCS1_PSS_PADDING, RSA_PSS_SALTLEN_DIGEST. */
	constexpr int GET_TAG = 0x10;
	constexpr int SET_TAG = 0x11;
	constexpr int RSA = 6;
	constexpr int EC = 408;
	constexpr int X25519 = 1034;
	constexpr int ED25519 = 1087;
	constexpr int PSS_PADDING = 6;
	constexpr int SALT_AS_DIGEST = -1;

	/* X509_V_ERR_*, and X509_CHECK_FLAG_NO_PARTIAL_WILDCARDS with NEVER_CHECK_SUBJECT: names are those
	   of subjectAltName only, a wildcard a whole label (RFC 9525). */
	constexpr int NO_ISSUER = 2;
	constexpr int NOT_YET_VALID = 9;
	constexpr int EXPIRED = 10;
	constexpr int SELF_SIGNED = 18;
	constexpr int SELF_SIGNED_IN_CHAIN = 19;
	constexpr int NO_LOCAL_ISSUER = 20;
	constexpr int NO_LEAF_SIGNATURE = 21;
	constexpr int UNTRUSTED = 27;
	constexpr unsigned int NAME_FLAGS = 0x4U | 0x20U;

	/* 112 bits: RSA keys of 2048, no SHA-1. */
	constexpr int SECURITY_LEVEL = 2;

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

	/* A new key pair of group; null when there is none. */
	[[nodiscard]] auto new_pair(const functions& f, const ca::tls::group group) noexcept -> void* {
		return group == ca::tls::group::x25519
			? ca::dl::foreign_call(f._evp_pkey_q_keygen, nullptr, nullptr, "X25519")
			: ca::dl::foreign_call(f._evp_pkey_q_keygen, nullptr, nullptr, "EC", "P-256");
	}

	[[nodiscard]] auto offer(void* const provider, const ca::tls::group group, const ca::span<ca::byte> share) noexcept -> ca::result<void*> {

		const functions& f = of(provider);
		void* const own = new_pair(f, group);
		if (own == nullptr) [[unlikely]]
			return refused(f);
		if (put_share(f, own, share)) [[likely]]
			return own;
		ca::dl::foreign_call(f._evp_pkey_free, own);
		return refused(f);
	}

	[[nodiscard]] auto complete(void* const provider, void* const own, const ca::tls::group group, const ca::span<const ca::byte> peer, const ca::span<ca::byte> secret) noexcept -> ca::result<void> {

		const functions& f = of(provider);
		void* const theirs = peer_key(f, own, group, peer);
		const bool done = theirs != nullptr && derive(f, own, theirs, secret);
		ca::dl::foreign_call(f._evp_pkey_free, theirs);
		return done ? ca::result<void>{} : ca::result<void>{refused(f)};
	}

	[[nodiscard]] auto agree(void* const provider, const ca::tls::group group, const ca::span<const ca::byte> peer, const ca::span<ca::byte> share, const ca::span<ca::byte> secret) noexcept -> ca::result<void> {

		const auto own = offer(provider, group, share);
		if (!own) [[unlikely]]
			return own.propagate();
		const auto done = complete(provider, *own, group, peer, secret);
		ca::dl::foreign_call(of(provider)._evp_pkey_free, *own);
		return done;
	}


	// -- SIGNATURE ----------------------------------------------------------

	/* Whether key is an EC key on the curve OpenSSL calls curve. */
	[[nodiscard]] auto is_on(const functions& f, const void* const key, const ca::sv::str curve) noexcept -> bool {

		char name[32] = {};
		ca::usz length = 0U;
		return ca::dl::foreign_call(f._evp_pkey_get_group_name, key, name, sizeof(name), &length) == 1 && ca::sv::str{name} == curve;
	}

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
		case EC:
			scheme = ca::tls::signature_scheme::ecdsa_secp256r1_sha256;
			return is_on(f, key, "prime256v1");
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

	/* Whether key is of the kind scheme is for. */
	[[nodiscard]] auto fits(const functions& f, const void* const key, const ca::tls::signature_scheme scheme) noexcept -> bool {

		const int kind = ca::dl::foreign_call(f._evp_pkey_get_base_id, key);
		switch (scheme) {
		case ca::tls::signature_scheme::ecdsa_secp256r1_sha256:
			return kind == EC && is_on(f, key, "prime256v1");
		case ca::tls::signature_scheme::ecdsa_secp384r1_sha384:
			return kind == EC && is_on(f, key, "secp384r1");
		case ca::tls::signature_scheme::rsa_pss_rsae_sha256:
			return kind == RSA && ca::dl::foreign_call(f._evp_pkey_get_bits, key) >= 2048;
		case ca::tls::signature_scheme::ed25519:
			return kind == ED25519;
		}
		return false;
	}

	[[nodiscard]] auto verify(void* const provider, void* const key, const ca::tls::signature_scheme scheme, const ca::span<const ca::byte> content, const ca::span<const ca::byte> signature) noexcept -> ca::result<void> {

		const functions& f = of(provider);
		if (!fits(f, key, scheme))
			return refused(f);
		void* const context = ca::dl::foreign_call(f._evp_md_ctx_new);
		if (context == nullptr) [[unlikely]]
			return ca::failure{ca::errc::out_of_memory};
		const void* hash = nullptr;
		if (scheme == ca::tls::signature_scheme::ecdsa_secp384r1_sha384)
			hash = ca::dl::foreign_call(f._evp_sha384);
		else if (scheme != ca::tls::signature_scheme::ed25519)
			hash = ca::dl::foreign_call(f._evp_sha256);
		void* options = nullptr;
		bool done = ca::dl::foreign_call(f._evp_digest_verify_init, context, &options, hash, nullptr, key) == 1;
		if (done && scheme == ca::tls::signature_scheme::rsa_pss_rsae_sha256)
			done = ca::dl::foreign_call(f._evp_pkey_ctx_set_rsa_padding, options, PSS_PADDING) == 1 && ca::dl::foreign_call(f._evp_pkey_ctx_set_rsa_pss_saltlen, options, SALT_AS_DIGEST) == 1;
		done = done && ca::dl::foreign_call(f._evp_digest_verify, context, signature.data(), signature.size(), content.data(), content.size()) == 1;
		ca::dl::foreign_call(f._evp_md_ctx_free, context);
		return done ? ca::result<void>{} : ca::result<void>{refused(f)};
	}


	// -- CERTIFICATES -------------------------------------------------------

	[[nodiscard]] auto new_roots(void* const provider, const bool of_system) noexcept -> ca::result<void*> {

		const functions& f = of(provider);
		void* const store = ca::dl::foreign_call(f._x509_store_new);
		if (store == nullptr) [[unlikely]]
			return ca::failure{ca::errc::out_of_memory};
		if (!of_system || ca::dl::foreign_call(f._x509_store_set_default_paths, store) == 1) [[likely]] {
			ca::dl::foreign_call(f._err_clear_error);
			return store;
		}
		ca::dl::foreign_call(f._x509_store_free, store);
		return refused(f);
	}

	/* A certificate from DER; null when it is none, or has something after it. */
	[[nodiscard]] auto read_certificate(const functions& f, const ca::span<const ca::byte> der) noexcept -> void* {

		const ca::byte* at = der.data();
		void* const certificate = ca::dl::foreign_call(f._d2i_x509, nullptr, &at, static_cast<long>(der.size()));
		if (certificate == nullptr || at == der.data() + der.size())
			return certificate;
		ca::dl::foreign_call(f._x509_free, certificate);
		return nullptr;
	}

	[[nodiscard]] auto add_root(void* const provider, void* const roots, const ca::span<const ca::byte> der) noexcept -> ca::result<void> {

		const functions& f = of(provider);
		void* const certificate = read_certificate(f, der);
		if (certificate == nullptr)
			return refused(f);
		const bool added = ca::dl::foreign_call(f._x509_store_add_cert, roots, certificate) == 1;
		ca::dl::foreign_call(f._x509_free, certificate);
		return added ? ca::result<void>{} : ca::result<void>{refused(f)};
	}

	auto free_roots(void* const provider, void* const roots) noexcept -> void {
		ca::dl::foreign_call(of(provider)._x509_store_free, roots);
	}

	/* Has the check of context fail unless the certificate is for name. */
	[[nodiscard]] auto expect_name(const functions& f, void* const context, const ca::sv::str name) noexcept -> bool {

		if (!ca::tls::impl::is_server_name(name))
			return false;
		char text[ca::tls::impl::MAX_NAME + 1U] = {};
		ca::copy_bytes(text, name.data(), name.size());
		void* const rules = ca::dl::foreign_call(f._x509_store_ctx_get0_param, context);
		ca::dl::foreign_call(f._x509_verify_param_set_auth_level, rules, SECURITY_LEVEL);
		ca::dl::foreign_call(f._x509_verify_param_set_hostflags, rules, NAME_FLAGS);
		if (ca::tls::impl::is_address(name))
			return ca::dl::foreign_call(f._x509_verify_param_set1_ip_asc, rules, text) == 1;
		return ca::dl::foreign_call(f._x509_verify_param_set1_host, rules, text, name.size()) == 1;
	}

	[[nodiscard]] auto reason_of(const int error) noexcept -> ca::tls::alert {
		switch (error) {
		case NOT_YET_VALID:
		case EXPIRED:
			return ca::tls::alert::certificate_expired;
		case NO_ISSUER:
		case SELF_SIGNED:
		case SELF_SIGNED_IN_CHAIN:
		case NO_LOCAL_ISSUER:
		case NO_LEAF_SIGNATURE:
		case UNTRUSTED:
			return ca::tls::alert::unknown_ca;
		default:
			return ca::tls::alert::bad_certificate;
		}
	}

	/* leaf's public key, once it is found good for name with others and the roots. */
	[[nodiscard]] auto judge(const functions& f, void* const roots, void* const leaf, void* const others, const ca::sv::str name) noexcept -> ca::result<void*, ca::tls::alert> {

		void* const context = ca::dl::foreign_call(f._x509_store_ctx_new);
		const bool ready = context != nullptr && ca::dl::foreign_call(f._x509_store_ctx_init, context, roots, leaf, others) == 1
			&& ca::dl::foreign_call(f._x509_store_ctx_set_default, context, "ssl_server") == 1;
		ca::tls::alert why = ca::tls::alert::internal_error;
		void* key = nullptr;
		if (ready) [[likely]] {
			why = ca::tls::alert::bad_certificate;
			if (expect_name(f, context, name)) {
				if (ca::dl::foreign_call(f._x509_verify_cert, context) == 1)
					key = ca::dl::foreign_call(f._x509_get_pubkey, leaf);
				else
					why = reason_of(ca::dl::foreign_call(f._x509_store_ctx_get_error, context));
			}
		}
		ca::dl::foreign_call(f._x509_store_ctx_free, context);
		if (key == nullptr)
			return ca::failure{why};
		return key;
	}

	[[nodiscard]] auto verify_chain(void* const provider, void* const roots, const ca::borrowed_slice<const ca::span<const ca::byte>> chain, const ca::sv::str name) noexcept -> ca::result<void*, ca::tls::alert> {

		const functions& f = of(provider);
		void* const all = ca::dl::foreign_call(f._openssl_sk_new_null);
		if (all == nullptr) [[unlikely]]
			return ca::failure{ca::tls::alert::internal_error};
		void* leaf = nullptr;
		bool whole = !chain.empty();
		for (const ca::span<const ca::byte> der : chain) {
			void* const certificate = read_certificate(f, der);
			whole = certificate != nullptr;
			if (!whole)
				break;
			leaf = leaf == nullptr ? certificate : leaf;
			if (ca::dl::foreign_call(f._openssl_sk_push, all, certificate) <= 0) [[unlikely]] {
				ca::dl::foreign_call(f._x509_free, certificate);
				whole = false;
				break;
			}
		}
		ca::result<void*, ca::tls::alert> judged = ca::failure{ca::tls::alert::bad_certificate};
		if (whole)
			judged = judge(f, roots, leaf, all, name);
		ca::dl::foreign_call(f._openssl_sk_pop_free, all, f._x509_free);
		ca::dl::foreign_call(f._err_clear_error);
		return judged;
	}

	constexpr ca::tls::crypto_table TABLE{
		sha256_begin, sha256_add, sha256_end, aead_begin, aead_end, seal, open, agree, load_key, free_key, sign,
		offer, complete, new_roots, add_root, free_roots, verify_chain, verify,
	};

} // namespace tls_test::of_openssl


inline tls_test::openssl::openssl(ca::dl::foreign_library&& library, const tls_test::openssl_functions& functions) noexcept
: _library{ca::move(library)}, _functions{functions} {
}

[[nodiscard]] inline auto tls_test::openssl::make(void) noexcept -> ca::result<self, ca::report<>> {

	auto opened = ca::dl::foreign_library::make("libcrypto.so.3");
	if (!opened)
		return ca::failure{ca::move(opened).error()};
	ca::dl::foreign_library& library = *opened;
	tls_test::openssl_functions functions{};
	bool found = true;
	found = tls_test::of_openssl::find(library, "SHA256_Init", functions._sha256_init) && found;
	found = tls_test::of_openssl::find(library, "SHA256_Update", functions._sha256_update) && found;
	found = tls_test::of_openssl::find(library, "SHA256_Final", functions._sha256_final) && found;
	found = tls_test::of_openssl::find(library, "EVP_CIPHER_CTX_new", functions._evp_cipher_ctx_new) && found;
	found = tls_test::of_openssl::find(library, "EVP_CIPHER_CTX_free", functions._evp_cipher_ctx_free) && found;
	found = tls_test::of_openssl::find(library, "EVP_CIPHER_CTX_ctrl", functions._evp_cipher_ctx_ctrl) && found;
	found = tls_test::of_openssl::find(library, "EVP_aes_128_gcm", functions._evp_aes_128_gcm) && found;
	found = tls_test::of_openssl::find(library, "EVP_chacha20_poly1305", functions._evp_chacha20_poly1305) && found;
	found = tls_test::of_openssl::find(library, "EVP_CipherInit_ex", functions._evp_cipher_init_ex) && found;
	found = tls_test::of_openssl::find(library, "EVP_CipherUpdate", functions._evp_cipher_update) && found;
	found = tls_test::of_openssl::find(library, "EVP_CipherFinal_ex", functions._evp_cipher_final_ex) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_Q_keygen", functions._evp_pkey_q_keygen) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_new", functions._evp_pkey_new) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_free", functions._evp_pkey_free) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_copy_parameters", functions._evp_pkey_copy_parameters) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_set1_encoded_public_key", functions._evp_pkey_set1_encoded_public_key) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_get1_encoded_public_key", functions._evp_pkey_get1_encoded_public_key) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_new_raw_public_key", functions._evp_pkey_new_raw_public_key) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_get_base_id", functions._evp_pkey_get_base_id) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_get_bits", functions._evp_pkey_get_bits) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_get_group_name", functions._evp_pkey_get_group_name) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_CTX_new", functions._evp_pkey_ctx_new) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_CTX_free", functions._evp_pkey_ctx_free) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_derive_init", functions._evp_pkey_derive_init) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_derive_set_peer", functions._evp_pkey_derive_set_peer) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_derive", functions._evp_pkey_derive) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_CTX_set_rsa_padding", functions._evp_pkey_ctx_set_rsa_padding) && found;
	found = tls_test::of_openssl::find(library, "EVP_PKEY_CTX_set_rsa_pss_saltlen", functions._evp_pkey_ctx_set_rsa_pss_saltlen) && found;
	found = tls_test::of_openssl::find(library, "d2i_AutoPrivateKey", functions._d2i_auto_private_key) && found;
	found = tls_test::of_openssl::find(library, "EVP_MD_CTX_new", functions._evp_md_ctx_new) && found;
	found = tls_test::of_openssl::find(library, "EVP_MD_CTX_free", functions._evp_md_ctx_free) && found;
	found = tls_test::of_openssl::find(library, "EVP_sha256", functions._evp_sha256) && found;
	found = tls_test::of_openssl::find(library, "EVP_DigestSignInit", functions._evp_digest_sign_init) && found;
	found = tls_test::of_openssl::find(library, "EVP_DigestSign", functions._evp_digest_sign) && found;
	found = tls_test::of_openssl::find(library, "EVP_sha384", functions._evp_sha384) && found;
	found = tls_test::of_openssl::find(library, "EVP_DigestVerifyInit", functions._evp_digest_verify_init) && found;
	found = tls_test::of_openssl::find(library, "EVP_DigestVerify", functions._evp_digest_verify) && found;
	found = tls_test::of_openssl::find(library, "d2i_X509", functions._d2i_x509) && found;
	found = tls_test::of_openssl::find(library, "X509_free", functions._x509_free) && found;
	found = tls_test::of_openssl::find(library, "X509_get_pubkey", functions._x509_get_pubkey) && found;
	found = tls_test::of_openssl::find(library, "X509_STORE_new", functions._x509_store_new) && found;
	found = tls_test::of_openssl::find(library, "X509_STORE_free", functions._x509_store_free) && found;
	found = tls_test::of_openssl::find(library, "X509_STORE_add_cert", functions._x509_store_add_cert) && found;
	found = tls_test::of_openssl::find(library, "X509_STORE_set_default_paths", functions._x509_store_set_default_paths) && found;
	found = tls_test::of_openssl::find(library, "X509_STORE_CTX_new", functions._x509_store_ctx_new) && found;
	found = tls_test::of_openssl::find(library, "X509_STORE_CTX_free", functions._x509_store_ctx_free) && found;
	found = tls_test::of_openssl::find(library, "X509_STORE_CTX_init", functions._x509_store_ctx_init) && found;
	found = tls_test::of_openssl::find(library, "X509_STORE_CTX_set_default", functions._x509_store_ctx_set_default) && found;
	found = tls_test::of_openssl::find(library, "X509_STORE_CTX_get0_param", functions._x509_store_ctx_get0_param) && found;
	found = tls_test::of_openssl::find(library, "X509_STORE_CTX_get_error", functions._x509_store_ctx_get_error) && found;
	found = tls_test::of_openssl::find(library, "X509_verify_cert", functions._x509_verify_cert) && found;
	found = tls_test::of_openssl::find(library, "X509_VERIFY_PARAM_set_auth_level", functions._x509_verify_param_set_auth_level) && found;
	found = tls_test::of_openssl::find(library, "X509_VERIFY_PARAM_set_hostflags", functions._x509_verify_param_set_hostflags) && found;
	found = tls_test::of_openssl::find(library, "X509_VERIFY_PARAM_set1_host", functions._x509_verify_param_set1_host) && found;
	found = tls_test::of_openssl::find(library, "X509_VERIFY_PARAM_set1_ip_asc", functions._x509_verify_param_set1_ip_asc) && found;
	found = tls_test::of_openssl::find(library, "OPENSSL_sk_new_null", functions._openssl_sk_new_null) && found;
	found = tls_test::of_openssl::find(library, "OPENSSL_sk_push", functions._openssl_sk_push) && found;
	found = tls_test::of_openssl::find(library, "OPENSSL_sk_pop_free", functions._openssl_sk_pop_free) && found;
	found = tls_test::of_openssl::find(library, "CRYPTO_free", functions._crypto_free) && found;
	found = tls_test::of_openssl::find(library, "ERR_clear_error", functions._err_clear_error) && found;
	if (found) [[likely]]
		return self{ca::move(library), functions};
	(void)library.cleanup();
	return ca::failure{ca::report<>{ca::errc::not_supported}};
}

[[nodiscard]] inline auto tls_test::openssl::crypto(void) noexcept -> ca::tls::crypto {
	return ca::tls::crypto{tls_test::of_openssl::TABLE, &_functions};
}

[[nodiscard]] inline auto tls_test::openssl::cleanup(void) noexcept -> ca::result<void> {
	return _library.cleanup();
}

#endif // ca_tests_tls_openssl_hpp
