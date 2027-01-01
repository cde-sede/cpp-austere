#ifndef ca_collections_tls_impl_x25519_hpp
#define ca_collections_tls_impl_x25519_hpp

#include "1-primitives/integers/byte.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- X25519 -------------------------------------------------------------

	/* @DOC X25519 (RFC 7748 5): writes the 32 bytes of scalar times point, both of 32 bytes; the
	   scalar is clamped, the top bit of point ignored, a point past 2^255 - 19 taken modulo it.
	   False when the product is all zero: point was of small order, and nothing was shared. A
	   Montgomery ladder of 255 steps, each the same whatever the scalar: no branch nor index
	   depends on it, on the point or on the product. */
	[[nodiscard]] auto x25519(ca::span<const ca::byte> scalar, ca::span<const ca::byte> point, ca::span<ca::byte> product) noexcept -> bool;

	/* @DOC The public share of a scalar: x25519 with the base point, 9. */
	auto x25519_share(ca::span<const ca::byte> scalar, ca::span<ca::byte> share) noexcept -> void;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_x25519_hpp
