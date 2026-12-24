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
			void (*_crypto_free)(void*, const char*, int);
			void (*_err_clear_error)(void);
	}; // struct openssl_functions

} // namespace ca::tls::impl

#endif // ca_resources_tls_impl_openssl_functions_hpp
