#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/tls/impl/pem.hpp"


namespace {

	/* The value of a base64 digit, 64 when c is none. */
	[[nodiscard]] constexpr auto digit_of(const char c) noexcept -> ca::u32 {

		if (c >= 'A' && c <= 'Z')
			return static_cast<ca::u32>(c - 'A');
		if (c >= 'a' && c <= 'z')
			return static_cast<ca::u32>(c - 'a') + 26U;
		if (c >= '0' && c <= '9')
			return static_cast<ca::u32>(c - '0') + 52U;
		return c == '+' ? 62U : (c == '/' ? 63U : 64U);
	}

} // namespace


[[nodiscard]] auto ca::tls::impl::next_pem(ca::sv::str& text) noexcept -> ca::optional<ca::tls::impl::pem_block> {

	const ca::sv::str opening = "-----BEGIN ";
	const ca::sv::str dashes = "-----";
	const auto begin = text.find(opening);
	if (!begin)
		return ca::nullopt;
	const ca::sv::str rest = text.without_prefix(*begin + opening.size());
	const auto label_end = rest.find(dashes);
	if (!label_end)
		return ca::nullopt;
	const ca::sv::str body = rest.without_prefix(*label_end + dashes.size());
	const auto end = body.find("-----END ");
	if (!end)
		return ca::nullopt;
	text = body.without_prefix(*end + dashes.size());
	return ca::tls::impl::pem_block{rest.prefix(*label_end), body.prefix(*end)};
}

[[nodiscard]] auto ca::tls::impl::decode_base64(const ca::sv::str base64, const ca::span<ca::byte> out) noexcept -> ca::result<ca::usz> {

	ca::u32 held = 0U;
	ca::usz digits = 0U;
	ca::usz padding = 0U;
	ca::usz size = 0U;
	for (const char c : base64) {
		if (c == '\n' || c == '\r' || c == ' ' || c == '\t')
			continue;
		const ca::u32 digit = digit_of(c);
		if (c == '=')
			++padding;
		else if (digit == 64U || padding != 0U)
			return ca::failure{ca::errc::invalid_argument};
		held = held << 6U | (digit & 63U);
		if (++digits % 4U != 0U)
			continue;
		if (padding > 2U || size + 3U > out.size())
			return ca::failure{ca::errc::invalid_argument};
		out[size++] = static_cast<ca::byte>(held >> 16U);
		if (padding < 2U)
			out[size++] = static_cast<ca::byte>(held >> 8U);
		if (padding < 1U)
			out[size++] = static_cast<ca::byte>(held);
	}
	if (digits % 4U != 0U || size == 0U)
		return ca::failure{ca::errc::invalid_argument};
	return size;
}
