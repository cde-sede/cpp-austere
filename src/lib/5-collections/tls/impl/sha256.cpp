#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/fill_bytes.hpp"
#include "5-collections/tls/impl/sha256.hpp"


namespace {

	constexpr ca::usz BLOCK = 64U;

	constexpr ca::u32 ROUNDS[64] = {
		0x428a2f98U, 0x71374491U, 0xb5c0fbcfU, 0xe9b5dba5U, 0x3956c25bU, 0x59f111f1U, 0x923f82a4U, 0xab1c5ed5U,
		0xd807aa98U, 0x12835b01U, 0x243185beU, 0x550c7dc3U, 0x72be5d74U, 0x80deb1feU, 0x9bdc06a7U, 0xc19bf174U,
		0xe49b69c1U, 0xefbe4786U, 0x0fc19dc6U, 0x240ca1ccU, 0x2de92c6fU, 0x4a7484aaU, 0x5cb0a9dcU, 0x76f988daU,
		0x983e5152U, 0xa831c66dU, 0xb00327c8U, 0xbf597fc7U, 0xc6e00bf3U, 0xd5a79147U, 0x06ca6351U, 0x14292967U,
		0x27b70a85U, 0x2e1b2138U, 0x4d2c6dfcU, 0x53380d13U, 0x650a7354U, 0x766a0abbU, 0x81c2c92eU, 0x92722c85U,
		0xa2bfe8a1U, 0xa81a664bU, 0xc24b8b70U, 0xc76c51a3U, 0xd192e819U, 0xd6990624U, 0xf40e3585U, 0x106aa070U,
		0x19a4c116U, 0x1e376c08U, 0x2748774cU, 0x34b0bcb5U, 0x391c0cb3U, 0x4ed8aa4aU, 0x5b9cca4fU, 0x682e6ff3U,
		0x748f82eeU, 0x78a5636fU, 0x84c87814U, 0x8cc70208U, 0x90befffaU, 0xa4506cebU, 0xbef9a3f7U, 0xc67178f2U,
	};

	[[nodiscard]] constexpr auto rotated(const ca::u32 word, const unsigned by) noexcept -> ca::u32 {
		return (word >> by) | (word << (32U - by));
	}

	[[nodiscard]] auto word_at(const ca::byte* const at) noexcept -> ca::u32 {
		return static_cast<ca::u32>(at[0]) << 24U | static_cast<ca::u32>(at[1]) << 16U | static_cast<ca::u32>(at[2]) << 8U | static_cast<ca::u32>(at[3]);
	}

	/* Takes count whole blocks at data into the eight words. */
	auto compress(ca::u32* const words, const ca::byte* data, ca::usz count) noexcept -> void {
		for (; count != 0U; --count, data += BLOCK) {
			ca::u32 w[64];
			for (ca::usz i = 0U; i < 16U; ++i)
				w[i] = word_at(data + 4U * i);
			for (ca::usz i = 16U; i < 64U; ++i) {
				const ca::u32 low = rotated(w[i - 15U], 7U) ^ rotated(w[i - 15U], 18U) ^ (w[i - 15U] >> 3U);
				const ca::u32 high = rotated(w[i - 2U], 17U) ^ rotated(w[i - 2U], 19U) ^ (w[i - 2U] >> 10U);
				w[i] = w[i - 16U] + low + w[i - 7U] + high;
			}
			ca::u32 a = words[0];
			ca::u32 b = words[1];
			ca::u32 c = words[2];
			ca::u32 d = words[3];
			ca::u32 e = words[4];
			ca::u32 f = words[5];
			ca::u32 g = words[6];
			ca::u32 h = words[7];
			for (ca::usz i = 0U; i < 64U; ++i) {
				const ca::u32 first = h + (rotated(e, 6U) ^ rotated(e, 11U) ^ rotated(e, 25U)) + ((e & f) ^ (~e & g)) + ROUNDS[i] + w[i];
				const ca::u32 second = (rotated(a, 2U) ^ rotated(a, 13U) ^ rotated(a, 22U)) + ((a & b) ^ (a & c) ^ (b & c));
				h = g;
				g = f;
				f = e;
				e = d + first;
				d = c;
				c = b;
				b = a;
				a = first + second;
			}
			words[0] += a;
			words[1] += b;
			words[2] += c;
			words[3] += d;
			words[4] += e;
			words[5] += f;
			words[6] += g;
			words[7] += h;
		}
	}

} // namespace


auto ca::tls::impl::sha256::begin(void) noexcept -> void {

	constexpr ca::u32 initial[8] = {
		0x6a09e667U, 0xbb67ae85U, 0x3c6ef372U, 0xa54ff53aU, 0x510e527fU, 0x9b05688cU, 0x1f83d9abU, 0x5be0cd19U,
	};
	for (ca::usz i = 0U; i < 8U; ++i)
		_words[i] = initial[i];
	_size = 0U;
}

auto ca::tls::impl::sha256::add(const ca::span<const ca::byte> bytes) noexcept -> void {

	const ca::byte* data = bytes.data();
	ca::usz left = bytes.size();
	const ca::usz held = static_cast<ca::usz>(_size % BLOCK);
	_size += left;
	if (held != 0U) {
		const ca::usz room = BLOCK - held;
		const ca::usz taken = left < room ? left : room;
		ca::copy_bytes(_block + held, data, taken);
		data += taken;
		left -= taken;
		if (taken != room)
			return;
		compress(_words, _block, 1U);
	}
	compress(_words, data, left / BLOCK);
	data += left - left % BLOCK;
	ca::copy_bytes(_block, data, left % BLOCK);
}

auto ca::tls::impl::sha256::end(const ca::span<ca::byte> digest) noexcept -> void {

	const ca::u64 bits = _size * 8U;
	ca::usz held = static_cast<ca::usz>(_size % BLOCK);
	_block[held++] = 0x80U;
	if (held > BLOCK - 8U) {
		ca::fill_bytes(_block + held, 0U, BLOCK - held);
		compress(_words, _block, 1U);
		held = 0U;
	}
	ca::fill_bytes(_block + held, 0U, BLOCK - 8U - held);
	for (ca::usz i = 0U; i < 8U; ++i)
		_block[BLOCK - 8U + i] = static_cast<ca::byte>(bits >> (56U - 8U * i));
	compress(_words, _block, 1U);
	for (ca::usz i = 0U; i < 8U; ++i)
		for (ca::usz j = 0U; j < 4U; ++j)
			digest[4U * i + j] = static_cast<ca::byte>(_words[i] >> (24U - 8U * j));
}
