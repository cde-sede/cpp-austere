#ifndef ca_collections_tls_impl_ecdsa_hpp
#define ca_collections_tls_impl_ecdsa_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- ECDSA --------------------------------------------------------------

	/* @DOC ECDSA (FIPS 186-4 6) as TLS 1.3 has it: P-256 with SHA-256, P-384 with SHA-384, the
	   hashing of content done here. Signatures are DER: a SEQUENCE of the two INTEGERs r and s.
	   Public keys are points as shares are: 4, then two coordinates, 65 or 97 bytes. */

	/* @DOC The most a signature on P-256 takes. */
	inline constexpr ca::usz ECDSA_P256_MAX = 72U;

	/* @DOC Signs content with a key of 32 big-endian bytes (p256_is_scalar), into signature, of
	   ECDSA_P256_MAX bytes or more; returns the size. The number used once comes from the key and
	   the content (RFC 6979): the same signature each time, and nothing asked of a random source.
	   The time does not depend on the key. */
	[[nodiscard]] auto ecdsa_p256_sign(ca::span<const ca::byte> key, ca::span<const ca::byte> content, ca::span<ca::byte> signature) noexcept -> ca::usz;

	/* @DOC Whether signature is content's by the key that point is the public half of. False as
	   well for a point off the curve and a signature that is not DER. */
	[[nodiscard]] auto ecdsa_p256_verify(ca::span<const ca::byte> point, ca::span<const ca::byte> content, ca::span<const ca::byte> signature) noexcept -> bool;

	[[nodiscard]] auto ecdsa_p384_verify(ca::span<const ca::byte> point, ca::span<const ca::byte> content, ca::span<const ca::byte> signature) noexcept -> bool;

	/* @DOC The same of a digest already made, of any hash: certificates are signed with others
	   than the curve's own. */
	[[nodiscard]] auto ecdsa_p256_verify_digest(ca::span<const ca::byte> point, ca::span<const ca::byte> digest, ca::span<const ca::byte> signature) noexcept -> bool;

	[[nodiscard]] auto ecdsa_p384_verify_digest(ca::span<const ca::byte> point, ca::span<const ca::byte> digest, ca::span<const ca::byte> signature) noexcept -> bool;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_ecdsa_hpp
