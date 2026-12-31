#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u8.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/trace/fail.hpp"
#include "5-collections/encode/impl/base64_into.hpp"


namespace {

	constexpr char STANDARD[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789+/";
	constexpr char URL[65] = "ABCDEFGHIJKLMNOPQRSTUVWXYZabcdefghijklmnopqrstuvwxyz0123456789-_";
	constexpr ca::u8 NONE = 64U;

	/* The value of every char as a digit of an alphabet, NONE for the others. */
	struct digit_values final {

			using self = digit_values;

			ca::u8 _of[256];

			consteval digit_values(const char* const digits) noexcept
			: _of{} {

				for (ca::u8& value : _of)
					value = NONE;
				for (ca::u8 i = 0U; i < 64U; ++i)
					_of[static_cast<ca::u8>(digits[i])] = i;
			}

	}; // struct digit_values

	constexpr digit_values STANDARD_VALUES{STANDARD};
	constexpr digit_values URL_VALUES{URL};

} // namespace


auto ca::impl::base64_into(const ca::span<const ca::byte> data, const ca::base64_alphabet alphabet, char* out) noexcept -> void {

	const char* const digits = alphabet == ca::base64_alphabet::standard ? STANDARD : URL;
	const ca::byte* at = data.data();
	ca::usz left = data.size();
	for (; left >= 3U; left -= 3U) {
		const ca::u32 three = static_cast<ca::u32>(at[0]) << 16U | static_cast<ca::u32>(at[1]) << 8U | at[2];
		out[0] = digits[three >> 18U];
		out[1] = digits[(three >> 12U) & 63U];
		out[2] = digits[(three >> 6U) & 63U];
		out[3] = digits[three & 63U];
		 at += 3;
		out += 4;
	}
	if (left == 0U)
		return;
	const ca::u32 last = static_cast<ca::u32>(at[0]) << 16U | (left == 2U ? static_cast<ca::u32>(at[1]) << 8U : 0U);
	out[0] = digits[last >> 18U];
	out[1] = digits[(last >> 12U) & 63U];
	if (left == 2U)
		out[2] = digits[(last >> 6U) & 63U];
	if (alphabet != ca::base64_alphabet::standard)
		return;
	if (left == 1U)
		out[2] = '=';
	out[3] = '=';
}

[[nodiscard]] auto ca::impl::base64_from(const ca::sv::str text, const ca::base64_alphabet alphabet, ca::byte* const out) noexcept -> ca::result<ca::usz> {

	const ca::u8* const values = alphabet == ca::base64_alphabet::standard ? STANDARD_VALUES._of : URL_VALUES._of;
	const char* const data = text.data();
	ca::usz size = text.size();
	ca::usz padding = 0U;
	while (padding < 2U && size != 0U && data[size - 1U] == '=') {
		--size;
		++padding;
	}
	if (size % 4U == 1U)
		return ca::trace::fail(ca::errc::invalid_argument, "base64: one character too many or three too few");
	if (padding != 0U && (size + padding) % 4U != 0U)
		return ca::trace::fail(ca::errc::invalid_argument, "base64: padding that does not end a group of four");

	ca::usz made = 0U;
	ca::usz at = 0U;
	ca::u32 wrong = 0U;
	for (; size - at >= 4U; at += 4U) {
		const ca::u32 a = values[static_cast<ca::u8>(data[at])];
		const ca::u32 b = values[static_cast<ca::u8>(data[at + 1U])];
		const ca::u32 c = values[static_cast<ca::u8>(data[at + 2U])];
		const ca::u32 d = values[static_cast<ca::u8>(data[at + 3U])];
		const ca::u32 three = a << 18U | b << 12U | c << 6U | d;
		      wrong |= a | b | c | d;
		out[made++] = static_cast<ca::byte>(three >> 16U);
		out[made++] = static_cast<ca::byte>(three >> 8U);
		out[made++] = static_cast<ca::byte>(three);
	}
	ca::u32 spare = 0U;
	if (size - at != 0U) {
		const ca::u32 a = values[static_cast<ca::u8>(data[at])];
		const ca::u32 b = values[static_cast<ca::u8>(data[at + 1U])];
		const ca::u32 c = size - at == 3U ? values[static_cast<ca::u8>(data[at + 2U])] : 0U;
		      wrong |= a | b | c;
		      spare = size - at == 3U ? c & 3U : b & 15U;
		out[made++] = static_cast<ca::byte>(a << 2U | b >> 4U);
		if (size - at == 3U)
			out[made++] = static_cast<ca::byte>(b << 4U | c >> 2U);
	}
	if ((wrong & NONE) != 0U)
		return ca::trace::fail(ca::errc::invalid_argument, "base64: a character that is not of the alphabet");
	if (spare != 0U)
		return ca::trace::fail(ca::errc::invalid_argument, "base64: bits set past the last byte");
	return made;
}
