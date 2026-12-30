#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/failure.hpp"
#include "5-collections/tls/alert.hpp"
#include "5-collections/tls/impl/alert_codes.hpp"
#include "5-collections/tls/impl/byte_reader.hpp"
#include "5-collections/tls/impl/handshake_message.hpp"
#include "5-collections/tls/impl/server_hello.hpp"


namespace {

	constexpr ca::u32 SUPPORTED_VERSIONS = 43U;
	constexpr ca::u32 COOKIE = 44U;
	constexpr ca::u32 KEY_SHARE = 51U;
	constexpr ca::u32 TLS_1_2 = 0x0303U;
	constexpr ca::u32 TLS_1_3 = 0x0304U;

	[[nodiscard]] auto refused(const ca::tls::alert alert) noexcept -> ca::failure<ca::error> {
		return ca::failure{ca::tls::impl::alert_error(alert)};
	}

} // namespace


/* A server without TLS 1.3 answers with a hello of its own version, whose extensions are not judged. */
[[nodiscard]] auto ca::tls::impl::read_server_hello(const ca::span<const ca::byte> body) noexcept -> ca::result<ca::tls::impl::server_hello> {

	ca::tls::impl::server_hello hello{};
	ca::tls::impl::byte_reader reader{body};
	const ca::u32 legacy = reader.number(2U);
	const ca::span<const ca::byte> random = reader.take(32U);
	  hello._session = reader.vector(1U);
	   hello._cipher = reader.number(2U);
	const ca::u32 compression = reader.number(1U);
	const ca::span<const ca::byte> extensions = reader.empty() ? ca::span<const ca::byte>{} : reader.vector(2U);
	if (!reader.is_whole() || !reader.empty())
		return refused(ca::tls::alert::decode_error);
	hello._is_retry = ca::borrowed_slice<const ca::byte>{random} == ca::borrowed_slice<const ca::byte>{ca::tls::impl::RETRY_RANDOM};

	ca::u32 version = 0U;
	bool versions = false;
	bool shares = false;
	bool cookies = false;
	bool repeated = false;
	bool foreign = false;
	bool broken = false;
	ca::tls::impl::byte_reader list{extensions};
	while (!list.empty()) {
		const ca::u32 type = list.number(2U);
		ca::tls::impl::byte_reader content{list.vector(2U)};
		if (type == SUPPORTED_VERSIONS) {
			repeated = repeated || versions;
			versions = true;
			 version = content.number(2U);
		}
		else if (type == KEY_SHARE) {
			    repeated = repeated || shares;
			      shares = true;
			hello._group = content.number(2U);
			if (!hello._is_retry)
				hello._share = content.vector(2U);
		}
		else if (type == COOKIE && hello._is_retry) {
			     repeated = repeated || cookies;
			      cookies = true;
			hello._cookie = content.vector(2U);
			       broken = broken || hello._cookie.empty();
		}
		else {
			foreign = true;
			continue;
		}
		broken = broken || !content.is_whole() || !content.empty();
	}
	if (!list.is_whole())
		return refused(ca::tls::alert::decode_error);
	if (legacy != TLS_1_2 || !versions)
		return refused(ca::tls::alert::protocol_version);
	if (broken)
		return refused(ca::tls::alert::decode_error);
	if (foreign)
		return refused(ca::tls::alert::unsupported_extension);
	if (repeated || version != TLS_1_3 || compression != 0U)
		return refused(ca::tls::alert::illegal_parameter);
	return hello;
}
