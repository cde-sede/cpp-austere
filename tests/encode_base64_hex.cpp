// expect: exit 0
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/encode/base64_alphabet.hpp"
#include "5-collections/encode/base64_decode.hpp"
#include "5-collections/encode/base64_encode.hpp"
#include "5-collections/encode/hex_decode.hpp"
#include "5-collections/encode/hex_encode.hpp"

using bytes = ca::span<const ca::byte>;
using ca::base64_alphabet;

static ca::byte data[4096];

[[nodiscard]] static auto encodes(const ca::sv::str plain, const ca::sv::str expected, const base64_alphabet alphabet) noexcept -> bool {

	auto text = ca::base64_encode(plain, alphabet);
	if (!text)
		return false;
	auto back = ca::base64_decode(text->view(), alphabet);
	bool same = text->view() == expected && back && back->size() == plain.size();
	for (ca::usz i = 0U; same && i < plain.size(); ++i)
		same = (*back)[i] == static_cast<ca::byte>(plain[i]);
	return text->cleanup() && back && back->cleanup() && same;
}

[[nodiscard]] static auto decodes(const ca::sv::str text, const ca::sv::str expected, const base64_alphabet alphabet = base64_alphabet::standard) noexcept -> bool {

	auto back = ca::base64_decode(text, alphabet);
	if (!back)
		return false;
	bool same = back->size() == expected.size();
	for (ca::usz i = 0U; same && i < expected.size(); ++i)
		same = (*back)[i] == static_cast<ca::byte>(expected[i]);
	return back->cleanup() && same;
}

[[nodiscard]] static auto refused(const ca::sv::str text, const base64_alphabet alphabet = base64_alphabet::standard) noexcept -> bool {

	auto back = ca::base64_decode(text, alphabet);
	if (back) {
		static_cast<void>(back->cleanup());
		return false;
	}
	return back.error() == ca::errc::invalid_argument;
}

auto main(void) -> int {
	// RFC 4648, section 10.
	if (!encodes("", "", base64_alphabet::standard) || !encodes("f", "Zg==", base64_alphabet::standard) || !encodes("fo", "Zm8=", base64_alphabet::standard)
		|| !encodes("foo", "Zm9v", base64_alphabet::standard) || !encodes("foob", "Zm9vYg==", base64_alphabet::standard)
		|| !encodes("fooba", "Zm9vYmE=", base64_alphabet::standard) || !encodes("foobar", "Zm9vYmFy", base64_alphabet::standard))
		return 1;
	if (!encodes("", "", base64_alphabet::url) || !encodes("f", "Zg", base64_alphabet::url) || !encodes("fo", "Zm8", base64_alphabet::url)
		|| !encodes("foob", "Zm9vYg", base64_alphabet::url) || !encodes("\xFB\xFF\xFE", "-__-", base64_alphabet::url)
		|| !encodes("\xFB\xFF\xFE", "+//+", base64_alphabet::standard))
		return 2;

	ca::u32 state = 77U;
	for (ca::byte& value : data) {
		state = state * 1664525U + 1013904223U;
		value = static_cast<ca::byte>(state >> 24U);
	}
	auto forty = ca::base64_encode(bytes{data, 40U});
	auto forty_one = ca::base64_encode(bytes{data, 41U}, base64_alphabet::url);
	auto hex = ca::hex_encode(bytes{data, 20U});
	if (!forty || !forty_one || !hex || forty->view() != "REOKhLMyiC+tAbt31SyWZ4B7YO294QLEDUghrc+qlveLEZatkHco2A=="
		|| forty_one->view() != "REOKhLMyiC-tAbt31SyWZ4B7YO294QLEDUghrc-qlveLEZatkHco2KA" || hex->view() != "44438a84b332882fad01bb77d52c9667807b60ed")
		return 3;
	if (!forty->cleanup() || !forty_one->cleanup() || !hex->cleanup())
		return 4;

	// Every length: there and back, in both alphabets and in hexadecimal.
	for (ca::usz size = 0U; size < 300U; ++size)
		for (const base64_alphabet alphabet : {base64_alphabet::standard, base64_alphabet::url}) {
			auto text = ca::base64_encode(bytes{data + size, size}, alphabet);
			if (!text || text->size() != (alphabet == base64_alphabet::standard ? (size + 2U) / 3U * 4U : (size * 4U + 2U) / 3U))
				return 5;
			auto back = ca::base64_decode(text->view(), alphabet);
			auto digits = ca::hex_encode(bytes{data + size, size});
			if (!back || back->size() != size || !digits || digits->size() != 2U * size)
				return 6;
			auto from_digits = ca::hex_decode(digits->view());
			if (!from_digits || from_digits->size() != size)
				return 7;
			for (ca::usz i = 0U; i < size; ++i) {
				if ((*back)[i] != data[size + i] || (*from_digits)[i] != data[size + i])
					return 8;
			}
			if (!text->cleanup() || !back->cleanup() || !digits->cleanup() || !from_digits->cleanup())
				return 9;
		}
	auto large = ca::base64_encode(data);
	if (!large || large->size() != 5464U)
		return 10;
	auto large_back = ca::base64_decode(large->view());
	if (!large_back || large_back->size() != sizeof(data) || !large->cleanup() || !large_back->cleanup())
		return 11;

	// Padding or none in either alphabet; nothing else that encode does not write.
	if (!decodes("Zg", "f") || !decodes("Zm8", "fo") || !decodes("Zg==", "f", base64_alphabet::url) || !decodes("Zm8=", "fo", base64_alphabet::url)
		|| !decodes("Zm9vYg", "foob") || !decodes("", ""))
		return 12;
	if (!refused("Z") || !refused("Zm9vY") || !refused("Zg=") || !refused("Zg===") || !refused("Zm8==") || !refused("Zm9v=") || !refused("Zm9v====")
		|| !refused("=") || !refused("==") || !refused("Z===") || !refused("Zg==Zg==") || !refused("Zm9v\n") || !refused("Zm 9v") || !refused(" Zm9v")
		|| !refused("Zm9v\r\nYmFy") || !refused("Zm9*") || !refused("Zm9\xC3\xA9"))
		return 13;
	if (!refused("Zh==") || !refused("Zm9=") || !refused("Zh") || !refused("Zm9"))
		return 14;
	if (!refused("-__-") || !refused("+//+", base64_alphabet::url) || !decodes("+//+", "\xFB\xFF\xFE") || !decodes("-__-", "\xFB\xFF\xFE", base64_alphabet::url))
		return 15;
	const ca::sv::str with_zero{"Zm9v\0mFy", 8U};
	if (!refused(with_zero))
		return 16;

	auto upper = ca::hex_decode("00fFAb10");
	if (!upper || upper->size() != 4U || (*upper)[0] != 0x00U || (*upper)[1] != 0xFFU || (*upper)[2] != 0xABU || (*upper)[3] != 0x10U || !upper->cleanup())
		return 17;
	auto nothing = ca::hex_decode("");
	if (!nothing || nothing->size() != 0U)
		return 18;
	for (const ca::sv::str wrong : {ca::sv::str{"0"}, ca::sv::str{"abc"}, ca::sv::str{"0g"}, ca::sv::str{"g0"}, ca::sv::str{"0x10"}, ca::sv::str{"ab cd"}, ca::sv::str{" abcd "},
		ca::sv::str{"a@"}, ca::sv::str{"`a"}, ca::sv::str{"/0"}, ca::sv::str{":0"}, ca::sv::str{"\xC3\xA9"}}) {
		const auto failed = ca::hex_decode(wrong);
		if (failed || failed.error() != ca::errc::invalid_argument)
			return 19;
	}
	return 0;
}
