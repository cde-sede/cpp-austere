// expect: exit 0
// link: both
// ca::bit_reverse, ca::parity and ca::redundant_sign_bits against bit-by-bit loops, every
// width, signed values of both signs; freestanding too, so no libgcc helper is called.
#include "ca/bit.hpp"
#include "ca/integers.hpp"

static_assert(ca::bit_reverse(ca::u8{0x01U}) == 0x80U);
static_assert(ca::bit_reverse(ca::u16{0x0003U}) == 0xC000U);
static_assert(ca::bit_reverse(ca::u32{0x12345678U}) == 0x1E6A2C48U);
static_assert(ca::bit_reverse(ca::u64{1U}) == 0x8000000000000000ULL);
static_assert(ca::parity(ca::u8{0x80U}) && !ca::parity(ca::u64{0x8000000000000001ULL}));
static_assert(ca::redundant_sign_bits(ca::i8{0}) == 7 && ca::redundant_sign_bits(ca::i8{-1}) == 7);
static_assert(ca::redundant_sign_bits(ca::i8{-128}) == 0 && ca::redundant_sign_bits(ca::i64{-2}) == 62);
static_assert(ca::redundant_sign_bits(ca::i16{0x00FF}) == 7 && ca::redundant_sign_bits(ca::i32{-256}) == 23);

static volatile ca::u64 seed = 0x9E3779B97F4A7C15ULL;

template <typename T>
[[nodiscard]] static auto reverse_slowly(const T value) noexcept -> T {

	T result = 0U;
	for (ca::usz i = 0U; i < ca::bits<T>; ++i)
		if ((value >> i) & 1U)
			result = static_cast<T>(result | (T{1} << (ca::bits<T> - 1U - i)));
	return result;
}

template <typename T>
[[nodiscard]] static auto parity_slowly(const T value) noexcept -> bool {

	bool odd = false;
	for (ca::usz i = 0U; i < ca::bits<T>; ++i)
		odd ^= ((value >> i) & 1U) != 0U;
	return odd;
}

template <typename S>
[[nodiscard]] static auto redundant_slowly(const S value) noexcept -> int {

	using U = ca::uint_of<ca::bits<S>>;
	const U bits = static_cast<U>(value);
	const U sign = (bits >> (ca::bits<S> - 1U)) & 1U;
	int count = 0;
	for (int i = static_cast<int>(ca::bits<S>) - 2; i >= 0 && ((bits >> i) & 1U) == sign; --i)
		++count;
	return count;
}

template <typename U, typename S>
[[nodiscard]] static auto check(const ca::u64 value) noexcept -> bool {

	const U u = static_cast<U>(value);
	const S s = static_cast<S>(u >> (value & 31U));
	return ca::bit_reverse(u) == reverse_slowly(u) && ca::parity(u) == parity_slowly(u) && ca::redundant_sign_bits(s) == redundant_slowly(s)
		&& ca::redundant_sign_bits(static_cast<S>(-s - 1)) == redundant_slowly(static_cast<S>(-s - 1));
}

auto main(void) -> int {

	ca::u64 value = seed;
	for (int i = 0; i < 20000; ++i) {
		value ^= value << 13U;
		value ^= value >> 7U;
		value ^= value << 17U;
		if (!check<ca::u8, ca::i8>(value))
			return 1;
		if (!check<ca::u16, ca::i16>(value))
			return 2;
		if (!check<ca::u32, ca::i32>(value))
			return 3;
		if (!check<ca::u64, ca::i64>(value))
			return 4;
	}
	return 0;
}
