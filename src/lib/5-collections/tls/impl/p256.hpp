#ifndef ca_collections_tls_impl_p256_hpp
#define ca_collections_tls_impl_p256_hpp

#include "1-primitives/integers/byte.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- P256 ---------------------------------------------------------------

	/* @DOC The key agreement on P-256 (NIST SP 800-56A 5.7.1.2). Scalars are 32 big-endian bytes,
	   shares 65: 4, then the two coordinates of a point. Times do not depend on the scalar. */

	/* @DOC Whether 32 bytes are a scalar: neither zero nor the order or more. */
	[[nodiscard]] auto p256_is_scalar(ca::span<const ca::byte> scalar) noexcept -> bool;

	/* @DOC The public share of a scalar: the scalar times the base point. */
	auto p256_share(ca::span<const ca::byte> scalar, ca::span<ca::byte> share) noexcept -> void;

	/* @DOC Writes the 32 bytes shared with the owner of a share: the first coordinate of scalar
	   times it. False when the share is not 65 bytes or not a point of the curve. */
	[[nodiscard]] auto p256_agree(ca::span<const ca::byte> scalar, ca::span<const ca::byte> share, ca::span<ca::byte> secret) noexcept -> bool;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_p256_hpp
