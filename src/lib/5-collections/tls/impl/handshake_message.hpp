#ifndef ca_collections_tls_impl_handshake_message_hpp
#define ca_collections_tls_impl_handshake_message_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/tls/group.hpp"
#include "5-collections/tls/impl/secret.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- HANDSHAKE MESSAGE --------------------------------------------------

	/* @DOC The types of handshake messages, their first byte (RFC 8446 4). */
	inline constexpr ca::u32 CLIENT_HELLO = 1U;
	inline constexpr ca::u32 SERVER_HELLO = 2U;
	inline constexpr ca::u32 NEW_SESSION_TICKET = 4U;
	inline constexpr ca::u32 ENCRYPTED_EXTENSIONS = 8U;
	inline constexpr ca::u32 CERTIFICATE = 11U;
	inline constexpr ca::u32 CERTIFICATE_REQUEST = 13U;
	inline constexpr ca::u32 CERTIFICATE_VERIFY = 15U;
	inline constexpr ca::u32 FINISHED = 20U;
	inline constexpr ca::u32 KEY_UPDATE = 24U;
	inline constexpr ca::u32 MESSAGE_HASH = 254U;

	/* @DOC The size of the largest public share. */
	inline constexpr ca::usz MAX_SHARE = 65U;

	/* @DOC The size of what a CertificateVerify signs. */
	inline constexpr ca::usz SIGNED_SIZE = 64U + 33U + 1U + ca::tls::impl::SECRET_SIZE;

	/* @DOC The random of a ServerHello that asks for another hello: SHA-256 of "HelloRetryRequest". */
	inline constexpr ca::byte RETRY_RANDOM[32] = {
		0xCFU, 0x21U, 0xADU, 0x74U, 0xE5U, 0x9AU, 0x61U, 0x11U, 0xBEU, 0x1DU, 0x8CU, 0x02U, 0x1EU, 0x65U, 0xB8U, 0x91U,
		0xC2U, 0xA2U, 0x11U, 0x16U, 0x7AU, 0xBBU, 0x8CU, 0x5EU, 0x07U, 0x9EU, 0x09U, 0xE2U, 0xC8U, 0xA8U, 0x33U, 0x9CU};

	/* @DOC The size of a public share of group. */
	[[nodiscard]] constexpr auto share_size(const ca::tls::group group) noexcept -> ca::usz {
		return group == ca::tls::group::x25519 ? 32U : ca::tls::impl::MAX_SHARE;
	}

	/* @DOC The body of a whole message, which must be of type. Fails with an alert. */
	[[nodiscard]] auto message_body(ca::span<const ca::byte> message, ca::u32 type) noexcept -> ca::result<ca::span<const ca::byte>>;

	/* @DOC What a server signs in its CertificateVerify, from the hash of the messages before it. */
	auto write_signed_content(const ca::tls::impl::secret& hash, ca::byte (&out)[ca::tls::impl::SIGNED_SIZE]) noexcept -> void;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_handshake_message_hpp
