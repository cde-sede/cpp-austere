#ifndef ca_collections_tls_impl_key_schedule_hpp
#define ca_collections_tls_impl_key_schedule_hpp

#include "1-primitives/integers/byte.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/tls/impl/secret.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- KEY SCHEDULE -------------------------------------------------------

	/* @DOC HMAC-SHA-256 of message under key, at most 64 bytes. */
	[[nodiscard]] auto hmac(const ca::tls::crypto& crypto, ca::span<const ca::byte> key, ca::span<const ca::byte> message) noexcept -> ca::tls::impl::secret;

	/* @DOC HKDF-Expand-Label of RFC 8446 7.1 into out, at most 32 bytes; context at most 32. */
	auto expand_label(const ca::tls::crypto& crypto, const ca::tls::impl::secret& secret, ca::sv::str label, ca::span<const ca::byte> context, ca::span<ca::byte> out) noexcept -> void;

	/* @DOC Derive-Secret of RFC 8446 7.1, the messages given by their hash. */
	[[nodiscard]] auto derive_secret(const ca::tls::crypto& crypto, const ca::tls::impl::secret& secret, ca::sv::str label, const ca::tls::impl::secret& hash) noexcept -> ca::tls::impl::secret;

	/* @DOC The Handshake Secret from what the key exchange gave, without a pre-shared key; then the
	   Master Secret from it. */
	[[nodiscard]] auto handshake_secret(const ca::tls::crypto& crypto, const ca::tls::impl::secret& shared) noexcept -> ca::tls::impl::secret;

	[[nodiscard]] auto master_secret(const ca::tls::crypto& crypto, const ca::tls::impl::secret& handshake) noexcept -> ca::tls::impl::secret;

	/* @DOC SHA-256 of nothing. */
	[[nodiscard]] auto empty_hash(const ca::tls::crypto& crypto) noexcept -> ca::tls::impl::secret;

	/* @DOC Whether a is b, in a time that does not depend on where they differ. */
	[[nodiscard]] auto same_secret(const ca::tls::impl::secret& a, ca::span<const ca::byte> b) noexcept -> bool;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_key_schedule_hpp
