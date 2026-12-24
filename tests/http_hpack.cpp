// expect: exit 0
// link: both
// Header compression against the examples of RFC 7541 C (literal and Huffman requests that share a
// dynamic table, responses that evict from it), and blocks that are wrong.
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/hpack_decoder.hpp"
#include "5-collections/http/impl/hpack_writer.hpp"
#include "5-collections/string/str.hpp"

namespace {

	using ca::http::impl::field_list;
	using ca::http::impl::hpack_decoder;

	auto digit(const char c) noexcept -> ca::u32 {
		return static_cast<ca::u32>(c <= '9' ? c - '0' : c - 'a' + 10);
	}

	/* Whether the block hex spells decodes to said, "name: value\n" per field. */
	auto reads(hpack_decoder& decoder, const ca::sv::str hex, const ca::sv::str said) noexcept -> bool {
		ca::byte block[256];
		for (ca::usz i = 0U; i < hex.size() / 2U; ++i)
			block[i] = static_cast<ca::byte>(digit(hex[2U * i]) << 4U | digit(hex[2U * i + 1U]));
		ca::http::field fields[8];
		char text[512];
		field_list list{fields, text, 8U, sizeof(text), 0U, 0U, 0U, false};
		if (!decoder.decode(ca::span<const ca::byte>{block, hex.size() / 2U}, list) || list._too_large)
			return false;
		ca::str got{};
		for (ca::usz i = 0U; i < list._count; ++i)
			if (!got.append(fields[i].name()) || !got.append(": ") || !got.append(fields[i].value()) || !got.append("\n"))
				return false;
		const bool same = got == said;
		return got.cleanup() && same;
	}

	auto refuses(const ca::sv::str hex) noexcept -> bool {
		hpack_decoder fresh{};
		return !reads(fresh, hex, "");
	}

} // namespace

auto main(void) -> int {

	const ca::sv::str first = ":method: GET\n:scheme: http\n:path: /\n:authority: www.example.com\n";
	const ca::sv::str second = ":method: GET\n:scheme: http\n:path: /\n:authority: www.example.com\ncache-control: no-cache\n";
	const ca::sv::str third = ":method: GET\n:scheme: https\n:path: /index.html\n:authority: www.example.com\ncustom-key: custom-value\n";
	hpack_decoder plain{};
	if (!reads(plain, "828684410f7777772e6578616d706c652e636f6d", first) || !reads(plain, "828684be58086e6f2d6361636865", second) || !reads(plain, "828785bf400a637573746f6d2d6b65790c637573746f6d2d76616c7565", third))
		return 1;
	hpack_decoder packed{};
	if (!reads(packed, "828684418cf1e3c2e5f23a6ba0ab90f4ff", first) || !reads(packed, "828684be5886a8eb10649cbf", second) || !reads(packed, "828785bf408825a849e95ba97d7f8925a849e95bb8e8b4bf", third))
		return 2;
	hpack_decoder evicting{};
	if (!reads(evicting, "3fe101488264025885aec3771a4b6196d07abe941054d444a8200595040b8166e082a62d1bff6e919d29ad171863c78f0b97c8e9ae82ae43d3", ":status: 302\ncache-control: private\ndate: Mon, 21 Oct 2013 20:13:21 GMT\nlocation: https://www.example.com\n"))
		return 4;
	if (!reads(evicting, "4883640effc1c0bf", ":status: 307\ncache-control: private\ndate: Mon, 21 Oct 2013 20:13:21 GMT\nlocation: https://www.example.com\n"))
		return 5;
	if (!refuses("80") || !refuses("be") || !refuses("bf") || !refuses("00") || !refuses("0005616263") || !refuses("3fe21f") || !refuses("8220") || !refuses("ffffffffffff") || !refuses("0082ffff01") || !refuses("00016181fe"))
		return 6;

	ca::byte block[256];
	ca::http::impl::hpack_writer writer{block};
	writer.put_status(200U);
	writer.put_field("Content-Type", "text/plain");
	writer.put_field("X-Mine", "1");
	writer.put_status(418U);
	char hex[512];
	const ca::usz size = static_cast<ca::usz>(writer._at - block);
	for (ca::usz i = 0U; i < size; ++i) {
		hex[2U * i] = "0123456789abcdef"[block[i] >> 4U];
		hex[2U * i + 1U] = "0123456789abcdef"[block[i] & 15U];
	}
	hpack_decoder reader{};
	const ca::usz again = size - 6U;
	if (!reads(reader, ca::sv::str{hex, 2U * again}, ":status: 200\ncontent-type: text/plain\nx-mine: 1\n") || !reads(reader, ca::sv::str{hex + 2U * again, 12U}, ":status: 418\n"))
		return 7;
	return 0;
}
