#ifndef ca_resources_tls_impl_openssl_functions_hpp
#define ca_resources_tls_impl_openssl_functions_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- OPENSSL FUNCTIONS --------------------------------------------------

	/* @DOC The functions of libcrypto used, OpenSSL 3's, by the names they have there in lower case. */
	struct openssl_functions final {
			using self = ca::tls::impl::openssl_functions;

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

} // namespace ca::tls::impl

#endif // ca_resources_tls_impl_openssl_functions_hpp
