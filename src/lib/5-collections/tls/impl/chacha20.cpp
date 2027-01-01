#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/chacha20.hpp"


namespace {

	constexpr ca::usz BLOCK = 64U;

	[[nodiscard]] auto word_at(const ca::byte* const at) noexcept -> ca::u32 {
		return static_cast<ca::u32>(at[0]) | static_cast<ca::u32>(at[1]) << 8U | static_cast<ca::u32>(at[2]) << 16U | static_cast<ca::u32>(at[3]) << 24U;
	}

	[[nodiscard]] constexpr auto rotated(const ca::u32 word, const unsigned by) noexcept -> ca::u32 {
		return (word << by) | (word >> (32U - by));
	}

	constexpr auto quarter(ca::u32& a, ca::u32& b, ca::u32& c, ca::u32& d) noexcept -> void {

		a += b;
		d = rotated(d ^ a, 16U);
		c += d;
		b = rotated(b ^ c, 12U);
		a += b;
		d = rotated(d ^ a, 8U);
		c += d;
		b = rotated(b ^ c, 7U);
	}

	/* The sixteen words a block starts from. */
	auto prepare(ca::u32* const start, const ca::span<const ca::byte> key, const ca::span<const ca::byte> nonce, const ca::u32 counter) noexcept -> void {

		start[0] = 0x61707865U;
		start[1] = 0x3320646eU;
		start[2] = 0x79622d32U;
		start[3] = 0x6b206574U;
		for (ca::usz i = 0U; i < 8U; ++i)
			start[4U + i] = word_at(key.data() + 4U * i);
		start[12] = counter;
		for (ca::usz i = 0U; i < 3U; ++i)
			start[13U + i] = word_at(nonce.data() + 4U * i);
	}

	/* The 64 bytes of key stream of the block start describes. */
	auto block(const ca::u32* const start, ca::byte* const stream) noexcept -> void {

		ca::u32 x[16];
		for (ca::usz i = 0U; i < 16U; ++i)
			x[i] = start[i];
		for (int round = 0; round < 10; ++round) {
			quarter(x[0], x[4], x[8], x[12]);
			quarter(x[1], x[5], x[9], x[13]);
			quarter(x[2], x[6], x[10], x[14]);
			quarter(x[3], x[7], x[11], x[15]);
			quarter(x[0], x[5], x[10], x[15]);
			quarter(x[1], x[6], x[11], x[12]);
			quarter(x[2], x[7], x[8], x[13]);
			quarter(x[3], x[4], x[9], x[14]);
		}
		for (ca::usz i = 0U; i < 16U; ++i) {
			const ca::u32 word = x[i] + start[i];
			     stream[4U * i] = static_cast<ca::byte>(word);
			stream[4U * i + 1U] = static_cast<ca::byte>(word >> 8U);
			stream[4U * i + 2U] = static_cast<ca::byte>(word >> 16U);
			stream[4U * i + 3U] = static_cast<ca::byte>(word >> 24U);
		}
		ca::wipe_bytes(x, sizeof(x));
	}

} // namespace


auto ca::tls::impl::chacha20(const ca::span<const ca::byte> key, const ca::span<const ca::byte> nonce, const ca::u32 counter, const ca::span<ca::byte> text) noexcept -> void {

	ca::u32 start[16];
	ca::byte stream[BLOCK];
	prepare(start, key, nonce, counter);
	ca::byte* at = text.data();
	ca::usz left = text.size();
	while (left != 0U) {
		block(start, stream);
		++start[12];
		const ca::usz taken = left < BLOCK ? left : BLOCK;
		for (ca::usz i = 0U; i < taken; ++i)
			at[i] = static_cast<ca::byte>(at[i] ^ stream[i]);
		at += taken;
		left -= taken;
	}
	ca::wipe_bytes(start, sizeof(start));
	ca::wipe_bytes(stream, sizeof(stream));
}

auto ca::tls::impl::chacha20_mac_key(const ca::span<const ca::byte> key, const ca::span<const ca::byte> nonce, const ca::span<ca::byte> mac_key) noexcept -> void {

	ca::u32 start[16];
	ca::byte stream[BLOCK];
	prepare(start, key, nonce, 0U);
	block(start, stream);
	for (ca::usz i = 0U; i < 32U; ++i)
		mac_key[i] = stream[i];
	ca::wipe_bytes(start, sizeof(start));
	ca::wipe_bytes(stream, sizeof(stream));
}
