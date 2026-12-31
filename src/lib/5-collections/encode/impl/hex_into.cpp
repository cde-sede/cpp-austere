#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u8.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/trace/fail.hpp"
#include "5-collections/encode/impl/hex_into.hpp"


namespace {

	constexpr char DIGITS[17] = "0123456789abcdef";

	/* The value of a digit, 16 or more for another character. */
	[[nodiscard]] auto value_of(const char digit) noexcept -> ca::u32 {

		const ca::u32 c = static_cast<ca::u8>(digit);
		if (c - '0' < 10U)
			return c - '0';
		const ca::u32 letter = (c | 0x20U) - 'a';
		return letter < 6U ? letter + 10U : 16U;
	}

} // namespace


auto ca::impl::hex_into(const ca::span<const ca::byte> data, char* const out) noexcept -> void {
	for (ca::usz i = 0U; i < data.size(); ++i) {
		     out[2U * i] = DIGITS[data[i] >> 4U];
		out[2U * i + 1U] = DIGITS[data[i] & 15U];
	}
}

[[nodiscard]] auto ca::impl::hex_from(const ca::sv::str text, ca::byte* const out) noexcept -> ca::result<ca::usz> {

	if (text.size() % 2U != 0U)
		return ca::trace::fail(ca::errc::invalid_argument, "hex: an odd number of digits");
	ca::u32 wrong = 0U;
	for (ca::usz i = 0U; i < text.size() / 2U; ++i) {
		const ca::u32 high = value_of(text[2U * i]);
		const ca::u32 low = value_of(text[2U * i + 1U]);
		wrong |= high | low;
		out[i] = static_cast<ca::byte>(high << 4U | low);
	}
	if (wrong >= 16U)
		return ca::trace::fail(ca::errc::invalid_argument, "hex: a character that is not a digit");
	return text.size() / 2U;
}
