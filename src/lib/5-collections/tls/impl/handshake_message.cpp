#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/fill_bytes.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/alert.hpp"
#include "5-collections/tls/impl/alert_codes.hpp"
#include "5-collections/tls/impl/byte_reader.hpp"
#include "5-collections/tls/impl/handshake_message.hpp"


[[nodiscard]] auto ca::tls::impl::message_body(const ca::span<const ca::byte> message, const ca::u32 type) noexcept -> ca::result<ca::span<const ca::byte>> {

	ca::tls::impl::byte_reader reader{message};
	if (reader.number(1U) != type)
		return ca::failure{ca::tls::impl::alert_error(ca::tls::alert::unexpected_message)};
	const ca::span<const ca::byte> body = reader.vector(3U);
	if (!reader.is_whole() || !reader.empty())
		return ca::failure{ca::tls::impl::alert_error(ca::tls::alert::decode_error)};
	return body;
}

auto ca::tls::impl::write_signed_content(const ca::tls::impl::secret& hash, ca::byte (&out)[ca::tls::impl::SIGNED_SIZE]) noexcept -> void {

	constexpr ca::sv::str PURPOSE = "TLS 1.3, server CertificateVerify";
	static_assert(PURPOSE.size() == 33U);
	ca::fill_bytes(out, ' ', 64U);
	ca::copy_bytes(out + 64U, PURPOSE.data(), PURPOSE.size());
	out[97U] = 0U;
	ca::copy_bytes(out + 98U, hash._bytes, sizeof(hash._bytes));
}
