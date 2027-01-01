#ifndef ca_collections_tls_impl_ed25519_hpp
#define ca_collections_tls_impl_ed25519_hpp

#include "1-primitives/integers/byte.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- ED25519 ------------------------------------------------------------

	/* @DOC Ed25519 (RFC 8032 5.1), the pure one: content is signed as it is, not its hash. Private
	   keys are seeds of 32 bytes, public keys 32 bytes, signatures 64. Signing takes the same time
	   whatever the seed. */

	/* @DOC The public key of a seed. */
	auto ed25519_public(ca::span<const ca::byte> seed, ca::span<ca::byte> key) noexcept -> void;

	/* @DOC Signs content with a seed and its public key, into the 64 bytes of signature: the same
	   signature each time, nothing asked of a random source. */
	auto ed25519_sign(ca::span<const ca::byte> seed, ca::span<const ca::byte> key, ca::span<const ca::byte> content, ca::span<ca::byte> signature) noexcept -> void;

	/* @DOC Whether signature is content's by the owner of key. False as well for a key that is not
	   a point written the one way there is, and for a signature whose second half is not under the
	   order. The equation checked is the one without the cofactor, as most libraries have it. */
	[[nodiscard]] auto ed25519_verify(ca::span<const ca::byte> key, ca::span<const ca::byte> content, ca::span<const ca::byte> signature) noexcept -> bool;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_ed25519_hpp
