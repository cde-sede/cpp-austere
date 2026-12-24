#ifndef ca_collections_tls_impl_secret_hpp
#define ca_collections_tls_impl_secret_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- SECRET -------------------------------------------------------------

	/* @DOC The size of SHA-256's digests, and so of every secret here. */
	inline constexpr ca::usz SECRET_SIZE = 32U;

	/* @DOC A digest, or a secret of the key schedule. */
	struct secret final {
			using self = ca::tls::impl::secret;

			ca::byte _bytes[ca::tls::impl::SECRET_SIZE];
	}; // struct secret

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_secret_hpp
