#include "1-primitives/bit/bit_reverse.hpp"
#include "1-primitives/bit/byteswap.hpp"
#include "1-primitives/bit/endian.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/aes_instructions.hpp"
#include "5-collections/tls/impl/ghash.hpp"


namespace {

	constexpr ca::usz BLOCK = 16U;

	/* Eight bytes as a big-endian word. */
	[[nodiscard, gnu::always_inline]] inline auto word_at(const ca::byte* const at) noexcept -> ca::u64 {

		ca::u64 word;
		ca::copy_bytes(&word, at, sizeof(word));
		return ca::endian::native == ca::endian::little ? ca::byteswap(word) : word;
	}

	/* The low 64 bits of the carry-less product of a and b. Each is cut in four words that keep one
	   bit in four: their integer products add at most 16 ones where the bits meet, and the three
	   empty bits above hold that sum, but for a 16 that leaves the word; the lowest bit of each sum
	   is the bit of the carry-less product. */
	[[nodiscard]] auto multiply_low(const ca::u64 a, const ca::u64 b) noexcept -> ca::u64 {

		constexpr ca::u64 one_in_four = 0x1111111111111111U;
		const ca::u64 a0 = a & one_in_four;
		const ca::u64 a1 = a & (one_in_four << 1U);
		const ca::u64 a2 = a & (one_in_four << 2U);
		const ca::u64 a3 = a & (one_in_four << 3U);
		const ca::u64 b0 = b & one_in_four;
		const ca::u64 b1 = b & (one_in_four << 1U);
		const ca::u64 b2 = b & (one_in_four << 2U);
		const ca::u64 b3 = b & (one_in_four << 3U);
		const ca::u64 c0 = (a0 * b0) ^ (a1 * b3) ^ (a2 * b2) ^ (a3 * b1);
		const ca::u64 c1 = (a0 * b1) ^ (a1 * b0) ^ (a2 * b3) ^ (a3 * b2);
		const ca::u64 c2 = (a0 * b2) ^ (a1 * b1) ^ (a2 * b0) ^ (a3 * b3);
		const ca::u64 c3 = (a0 * b3) ^ (a1 * b2) ^ (a2 * b1) ^ (a3 * b0);
		return (c0 & one_in_four) | (c1 & (one_in_four << 1U)) | (c2 & (one_in_four << 2U)) | (c3 & (one_in_four << 3U));
	}

	/* The whole product without the instruction: its high half is the low half of the product of
	   the operands reversed, reversed and moved down one bit. */
	[[gnu::noinline]] auto multiply_by_logic(const ca::u64 a, const ca::u64 b, ca::u64& low, ca::u64& high) noexcept -> void {

		 low = multiply_low(a, b);
		high = ca::bit_reverse(multiply_low(ca::bit_reverse(a), ca::bit_reverse(b))) >> 1U;
	}

	[[gnu::always_inline]] inline auto multiply(const bool instructions, const ca::u64 a, const ca::u64 b, ca::u64& low, ca::u64& high) noexcept -> void {

		if (instructions)
			ca::tls::impl::carryless_multiply_instruction(a, b, low, high);
		else
			multiply_by_logic(a, b, low, high);
	}

	/* The two words of a block, the first eight bytes in the upper one. */
	struct element final {
			using self = element;

			ca::u64 _low;
			ca::u64 _high;
	}; // struct element

	[[nodiscard]] auto element_at(const ca::byte* const at) noexcept -> element {
		return element{word_at(at + 8U), word_at(at)};
	}

	/* a times b into the four words at product, xored with what they hold: three multiplications
	   of halves, the middle one of the sums giving both cross terms. */
	auto accumulate(const bool instructions, ca::u64* const product, const element& a, const element& b) noexcept -> void {

		ca::u64 low[2];
		ca::u64 high[2];
		ca::u64 middle[2];
		multiply(instructions, a._low, b._low, low[0], low[1]);
		multiply(instructions, a._high, b._high, high[0], high[1]);
		multiply(instructions, a._low ^ a._high, b._low ^ b._high, middle[0], middle[1]);
		middle[0] ^= low[0] ^ high[0];
		middle[1] ^= low[1] ^ high[1];
		product[0] ^= low[0];
		product[1] ^= low[1] ^ middle[0];
		product[2] ^= high[0] ^ middle[1];
		product[3] ^= high[1];
	}

	/* A block read as two big-endian words is its polynomial with the bits in reverse order, the
	   coefficient of 1 on top. The product of two such is the reversed product one bit too low:
	   it is moved up, and its low half, the coefficients of x^128 and more, folded into the high
	   half by x^128 = x^7 + x^2 + x + 1, one word at a time. */
	[[nodiscard]] auto reduced(const ca::u64* const product) noexcept -> element {

		const ca::u64 v0 = product[0] << 1U;
		ca::u64 v1 = product[1] << 1U | product[0] >> 63U;
		ca::u64 v2 = product[2] << 1U | product[1] >> 63U;
		ca::u64 v3 = product[3] << 1U | product[2] >> 63U;
		v2 ^= v0 ^ (v0 >> 1U) ^ (v0 >> 2U) ^ (v0 >> 7U);
		v1 ^= (v0 << 63U) ^ (v0 << 62U) ^ (v0 << 57U);
		v3 ^= v1 ^ (v1 >> 1U) ^ (v1 >> 2U) ^ (v1 >> 7U);
		v2 ^= (v1 << 63U) ^ (v1 << 62U) ^ (v1 << 57U);
		return element{v2, v3};
	}

} // namespace


auto ca::tls::impl::ghash::begin(const ca::span<const ca::byte> secret, const bool instructions) noexcept -> void {

	const element first = element_at(secret.data());
	element power = first;
	for (ca::usz i = 0U; i < 4U; ++i) {
		     _powers[2U * i] = power._low;
		_powers[2U * i + 1U] = power._high;
		ca::u64 product[4] = {};
		accumulate(instructions, product, power, first);
		power = reduced(product);
	}
	      _sum[0] = 0U;
	      _sum[1] = 0U;
	_instructions = instructions;
}

/* Four blocks at a time while there are: the sum so far and the first by the fourth power of the
   secret, the next by the third, and so on, products that do not wait for each other, reduced once
   together. */
auto ca::tls::impl::ghash::add(const ca::span<const ca::byte> bytes) noexcept -> void {

	const element powers[4] = {{_powers[0], _powers[1]}, {_powers[2], _powers[3]}, {_powers[4], _powers[5]}, {_powers[6], _powers[7]}};
	element sum{_sum[0], _sum[1]};
	const ca::byte* at = bytes.data();
	ca::usz left = bytes.size();
	for (; left >= 4U * BLOCK; left -= 4U * BLOCK, at += 4U * BLOCK) {
		ca::u64 product[4] = {};
		const element first = element_at(at);
		accumulate(_instructions, product, element{sum._low ^ first._low, sum._high ^ first._high}, powers[3]);
		accumulate(_instructions, product, element_at(at + BLOCK), powers[2]);
		accumulate(_instructions, product, element_at(at + 2U * BLOCK), powers[1]);
		accumulate(_instructions, product, element_at(at + 3U * BLOCK), powers[0]);
		sum = reduced(product);
	}
	ca::byte last[BLOCK] = {};
	ca::copy_bytes(last, at + (left - left % BLOCK), left % BLOCK);
	for (; left != 0U; left -= left < BLOCK ? left : BLOCK, at += BLOCK) {
		const element block = element_at(left < BLOCK ? last : at);
		ca::u64 product[4] = {};
		accumulate(_instructions, product, element{sum._low ^ block._low, sum._high ^ block._high}, powers[0]);
		sum = reduced(product);
	}
	_sum[0] = sum._low;
	_sum[1] = sum._high;
}

auto ca::tls::impl::ghash::end(const ca::span<ca::byte> hash) noexcept -> void {

	for (ca::usz i = 0U; i < 8U; ++i) {
		     hash[i] = static_cast<ca::byte>(_sum[1] >> (56U - 8U * i));
		hash[8U + i] = static_cast<ca::byte>(_sum[0] >> (56U - 8U * i));
	}
	ca::wipe_bytes(this, sizeof(*this));
}
