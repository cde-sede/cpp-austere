#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/aes128.hpp"
#include "5-collections/tls/impl/aes_instructions.hpp"


namespace {

	constexpr ca::usz BLOCK = 16U;
	constexpr ca::usz BATCH = 4U * BLOCK;
	constexpr ca::usz ROUNDS = 10U;

	/* Bit i of byte p of the batch is bit p of word i: 64 bytes, each a polynomial over two
	   elements whose eight coefficients lie in eight words. Byte p of a block is row p % 4 of column
	   p / 4 of the AES state. */
	struct sliced final {
			using self = sliced;

			ca::u64 _bits[8];
	}; // struct sliced

	[[nodiscard]] auto word_at(const ca::byte* const at) noexcept -> ca::u64 {

		ca::u64 word = 0U;
		for (ca::usz i = 0U; i < 8U; ++i)
			word |= static_cast<ca::u64>(at[i]) << (8U * i);
		return word;
	}

	/* The multiplications gather the low bit of each of eight bytes into one byte, and spread four
	   bits to the top bit of four bytes: every partial product falls on a bit of its own. */
	auto to_bits(sliced& out, const ca::byte* const bytes) noexcept -> void {

		for (ca::u64& bits : out._bits)
			bits = 0U;
		for (ca::usz word = 0U; word < 8U; ++word) {
			const ca::u64 eight = word_at(bytes + 8U * word);
			for (ca::usz i = 0U; i < 8U; ++i)
				out._bits[i] |= ((((eight >> i) & 0x0101010101010101U) * 0x0102040810204080U) >> 56U) << (8U * word);
		}
	}

	auto to_bytes(ca::byte* const bytes, const sliced& in) noexcept -> void {
		for (ca::usz word = 0U; word < 8U; ++word) {
			ca::u64 eight = 0U;
			for (ca::usz i = 0U; i < 8U; ++i) {
				const ca::u64 here = (in._bits[i] >> (8U * word)) & 0xffU;
				const ca::u64 spread = ((here & 0x0fU) * 0x0102040810204080U) | ((here & 0xf0U) * 0x0102040810204080U);
				eight |= ((spread & 0x8080808080808080U) >> 7U) << i;
			}
			for (ca::usz i = 0U; i < 8U; ++i)
				bytes[8U * word + i] = static_cast<ca::byte>(eight >> (8U * i));
		}
	}

	/* The 15 coefficients at product, modulo x^8 + x^4 + x^3 + x + 1. */
	auto reduce(sliced& out, ca::u64* const product) noexcept -> void {

		for (ca::usz i = 14U; i >= 8U; --i) {
			product[i - 4U] ^= product[i];
			product[i - 5U] ^= product[i];
			product[i - 7U] ^= product[i];
			product[i - 8U] ^= product[i];
		}
		for (ca::usz i = 0U; i < 8U; ++i)
			out._bits[i] = product[i];
	}

	/* Each byte of a times the same byte of b, in the field of 256 elements. */
	auto multiply(sliced& out, const sliced& a, const sliced& b) noexcept -> void {

		const ca::u64* const l = a._bits;
		const ca::u64* const r = b._bits;
		ca::u64 product[15] = {
			(l[0] & r[0]),
			(l[0] & r[1]) ^ (l[1] & r[0]),
			(l[0] & r[2]) ^ (l[1] & r[1]) ^ (l[2] & r[0]),
			(l[0] & r[3]) ^ (l[1] & r[2]) ^ (l[2] & r[1]) ^ (l[3] & r[0]),
			(l[0] & r[4]) ^ (l[1] & r[3]) ^ (l[2] & r[2]) ^ (l[3] & r[1]) ^ (l[4] & r[0]),
			(l[0] & r[5]) ^ (l[1] & r[4]) ^ (l[2] & r[3]) ^ (l[3] & r[2]) ^ (l[4] & r[1]) ^ (l[5] & r[0]),
			(l[0] & r[6]) ^ (l[1] & r[5]) ^ (l[2] & r[4]) ^ (l[3] & r[3]) ^ (l[4] & r[2]) ^ (l[5] & r[1]) ^ (l[6] & r[0]),
			(l[0] & r[7]) ^ (l[1] & r[6]) ^ (l[2] & r[5]) ^ (l[3] & r[4]) ^ (l[4] & r[3]) ^ (l[5] & r[2]) ^ (l[6] & r[1]) ^ (l[7] & r[0]),
			(l[1] & r[7]) ^ (l[2] & r[6]) ^ (l[3] & r[5]) ^ (l[4] & r[4]) ^ (l[5] & r[3]) ^ (l[6] & r[2]) ^ (l[7] & r[1]),
			(l[2] & r[7]) ^ (l[3] & r[6]) ^ (l[4] & r[5]) ^ (l[5] & r[4]) ^ (l[6] & r[3]) ^ (l[7] & r[2]),
			(l[3] & r[7]) ^ (l[4] & r[6]) ^ (l[5] & r[5]) ^ (l[6] & r[4]) ^ (l[7] & r[3]),
			(l[4] & r[7]) ^ (l[5] & r[6]) ^ (l[6] & r[5]) ^ (l[7] & r[4]),
			(l[5] & r[7]) ^ (l[6] & r[6]) ^ (l[7] & r[5]),
			(l[6] & r[7]) ^ (l[7] & r[6]),
			(l[7] & r[7]),
		};
		reduce(out, product);
	}

	/* Each byte of a, squared count times: the coefficient of x^i goes to x^2i, and those of x^8,
	   x^10, x^12 and x^14 come back down by the modulus. */
	auto square(sliced& out, const sliced& a, const int count) noexcept -> void {

		sliced now = a;
		for (int done = 0; done < count; ++done) {
			const ca::u64 a4 = now._bits[4];
			const ca::u64 a5 = now._bits[5];
			const ca::u64 a6 = now._bits[6];
			const ca::u64 a7 = now._bits[7];
			const ca::u64 a46 = a4 ^ a6;
			const ca::u64 a57 = a5 ^ a7;
			now._bits[6] = now._bits[3] ^ a5;
			now._bits[4] = now._bits[2] ^ a4 ^ a7;
			now._bits[2] = now._bits[1] ^ a5;
			now._bits[0] = now._bits[0] ^ a46;
			now._bits[1] = a46 ^ a7;
			now._bits[3] = a46 ^ a57;
			now._bits[5] = a5 ^ a6;
			now._bits[7] = a6 ^ a7;
		}
		out = now;
	}

	/* The S-box: the inverse of each byte, its power 254, then the affine map of FIPS 197 5.1.1. */
	auto substitute(sliced& state) noexcept -> void {

		sliced p2;
		sliced p3;
		sliced p12;
		sliced p15;
		sliced inverse;
		square(p2, state, 1);
		multiply(p3, p2, state);
		square(p12, p3, 2);
		multiply(p15, p12, p3);
		square(inverse, p15, 4);
		multiply(inverse, inverse, p12);
		multiply(inverse, inverse, p2);
		for (ca::usz i = 0U; i < 8U; ++i)
			state._bits[i] = inverse._bits[i] ^ inverse._bits[(i + 4U) % 8U] ^ inverse._bits[(i + 5U) % 8U] ^ inverse._bits[(i + 6U) % 8U] ^ inverse._bits[(i + 7U) % 8U];
		state._bits[0] = ~state._bits[0];
		state._bits[1] = ~state._bits[1];
		state._bits[5] = ~state._bits[5];
		state._bits[6] = ~state._bits[6];
	}

	/* Row r of each block, the bits r, r + 4, r + 8 and r + 12 of each 16, turned r columns. */
	auto shift_rows(sliced& state) noexcept -> void {
		for (ca::u64& bits : state._bits)
			bits = (bits & 0x1111111111111111U)
				| ((bits & 0x2220222022202220U) >> 4U) | ((bits & 0x0002000200020002U) << 12U)
				| ((bits & 0x4400440044004400U) >> 8U) | ((bits & 0x0044004400440044U) << 8U)
				| ((bits & 0x8000800080008000U) >> 12U) | ((bits & 0x0888088808880888U) << 4U);
	}

	/* Each byte becomes twice itself, thrice the next of its column, and the two others. */
	auto mix_columns(sliced& state) noexcept -> void {

		ca::u64 next[8];
		ca::u64 others[8];
		for (ca::usz i = 0U; i < 8U; ++i) {
			const ca::u64 here = state._bits[i];
			const ca::u64 one = ((here >> 1U) & 0x7777777777777777U) | ((here << 3U) & 0x8888888888888888U);
			const ca::u64 two = ((here >> 2U) & 0x3333333333333333U) | ((here << 2U) & 0xccccccccccccccccU);
			const ca::u64 three = ((here >> 3U) & 0x1111111111111111U) | ((here << 1U) & 0xeeeeeeeeeeeeeeeeU);
			  next[i] = here ^ one;
			others[i] = one ^ two ^ three;
		}
		state._bits[0] = others[0] ^ next[7];
		state._bits[1] = others[1] ^ next[0] ^ next[7];
		state._bits[2] = others[2] ^ next[1];
		state._bits[3] = others[3] ^ next[2] ^ next[7];
		state._bits[4] = others[4] ^ next[3] ^ next[7];
		state._bits[5] = others[5] ^ next[4];
		state._bits[6] = others[6] ^ next[5];
		state._bits[7] = others[7] ^ next[6];
	}

	/* The round key of one block, on the four of the batch. */
	auto add_key(sliced& state, const ca::u16* const key) noexcept -> void {
		for (ca::usz i = 0U; i < 8U; ++i)
			state._bits[i] ^= key[i] * 0x0001000100010001U;
	}

	/* One batch of 64 bytes, in place. */
	auto encrypt_sliced(const ca::u16* const keys, ca::byte* const batch) noexcept -> void {

		sliced state;
		to_bits(state, batch);
		add_key(state, keys);
		for (ca::usz round = 1U; round < ROUNDS; ++round) {
			substitute(state);
			shift_rows(state);
			mix_columns(state);
			add_key(state, keys + 8U * round);
		}
		substitute(state);
		shift_rows(state);
		add_key(state, keys + 8U * ROUNDS);
		to_bytes(batch, state);
		ca::wipe_bytes(&state, sizeof(state));
	}

} // namespace


auto ca::tls::impl::aes128::begin(const ca::span<const ca::byte> key, const bool instructions) noexcept -> void {

	_instructions = instructions;
	ca::copy_bytes(_keys, key.data(), BLOCK);
	ca::byte constant = 1U;
	ca::byte batch[BATCH] = {};
	sliced state;
	for (ca::usz round = 1U; round <= ROUNDS; ++round) {
		ca::byte* const now = _keys + BLOCK * round;
		const ca::byte* const before = now - BLOCK;
		for (ca::usz i = 0U; i < 4U; ++i)
			batch[i] = before[12U + (i + 1U) % 4U];
		to_bits(state, batch);
		substitute(state);
		to_bytes(batch, state);
		batch[0] = static_cast<ca::byte>(batch[0] ^ constant);
		constant = static_cast<ca::byte>((constant << 1U) ^ ((constant >> 7U) * 0x1bU));
		for (ca::usz i = 0U; i < 4U; ++i)
			now[i] = static_cast<ca::byte>(before[i] ^ batch[i]);
		for (ca::usz i = 4U; i < BLOCK; ++i)
			now[i] = static_cast<ca::byte>(before[i] ^ now[i - 4U]);
	}
	for (ca::usz round = 0U; round <= ROUNDS; ++round) {
		ca::copy_bytes(batch, _keys + BLOCK * round, BLOCK);
		to_bits(state, batch);
		for (ca::usz i = 0U; i < 8U; ++i)
			_sliced[8U * round + i] = static_cast<ca::u16>(state._bits[i]);
	}
	ca::wipe_bytes(batch, sizeof(batch));
	ca::wipe_bytes(&state, sizeof(state));
}

auto ca::tls::impl::aes128::encrypt(const ca::span<const ca::byte> in, const ca::span<ca::byte> out) const noexcept -> void {

	if (_instructions) {
		ca::tls::impl::aes128_encrypt_instructions(_keys, in.data(), out.data(), in.size() / BLOCK);
		return;
	}
	ca::byte batch[BATCH] = {};
	for (ca::usz at = 0U; at < in.size(); at += BATCH) {
		const ca::usz size = in.size() - at < BATCH ? in.size() - at : BATCH;
		ca::copy_bytes(batch, in.data() + at, size);
		encrypt_sliced(_sliced, batch);
		ca::copy_bytes(out.data() + at, batch, size);
	}
	ca::wipe_bytes(batch, sizeof(batch));
}
