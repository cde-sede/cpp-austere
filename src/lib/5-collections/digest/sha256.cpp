#include "1-primitives/bit/rotr.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "5-collections/digest/sha256.hpp"


namespace {

	/* The first 32 bits of the fractional parts of the cube roots of the first 64 primes. */
	constexpr ca::u32 ROUND[64] = {
		0x428A'2F98U, 0x7137'4491U, 0xB5C0'FBCFU, 0xE9B5'DBA5U, 0x3956'C25BU, 0x59F1'11F1U, 0x923F'82A4U, 0xAB1C'5ED5U,
		0xD807'AA98U, 0x1283'5B01U, 0x2431'85BEU, 0x550C'7DC3U, 0x72BE'5D74U, 0x80DE'B1FEU, 0x9BDC'06A7U, 0xC19B'F174U,
		0xE49B'69C1U, 0xEFBE'4786U, 0x0FC1'9DC6U, 0x240C'A1CCU, 0x2DE9'2C6FU, 0x4A74'84AAU, 0x5CB0'A9DCU, 0x76F9'88DAU,
		0x983E'5152U, 0xA831'C66DU, 0xB003'27C8U, 0xBF59'7FC7U, 0xC6E0'0BF3U, 0xD5A7'9147U, 0x06CA'6351U, 0x1429'2967U,
		0x27B7'0A85U, 0x2E1B'2138U, 0x4D2C'6DFCU, 0x5338'0D13U, 0x650A'7354U, 0x766A'0ABBU, 0x81C2'C92EU, 0x9272'2C85U,
		0xA2BF'E8A1U, 0xA81A'664BU, 0xC24B'8B70U, 0xC76C'51A3U, 0xD192'E819U, 0xD699'0624U, 0xF40E'3585U, 0x106A'A070U,
		0x19A4'C116U, 0x1E37'6C08U, 0x2748'774CU, 0x34B0'BCB5U, 0x391C'0CB3U, 0x4ED8'AA4AU, 0x5B9C'CA4FU, 0x682E'6FF3U,
		0x748F'82EEU, 0x78A5'636FU, 0x84C8'7814U, 0x8CC7'0208U, 0x90BE'FFFAU, 0xA450'6CEBU, 0xBEF9'A3F7U, 0xC671'78F2U};

	/* The first 32 bits of the fractional parts of the square roots of the first 8 primes. */
	constexpr ca::u32 START[8] = {0x6A09'E667U, 0xBB67'AE85U, 0x3C6E'F372U, 0xA54F'F53AU, 0x510E'527FU, 0x9B05'688CU, 0x1F83'D9ABU, 0x5BE0'CD19U};

	/* One block of 64 bytes into the eight words. */
	auto compress(ca::u32* const words, const ca::byte* const block) noexcept -> void {

		ca::u32 w[64];
		for (ca::u32 i = 0U; i < 16U; ++i)
			w[i] = static_cast<ca::u32>(block[4U * i]) << 24U | static_cast<ca::u32>(block[4U * i + 1U]) << 16U | static_cast<ca::u32>(block[4U * i + 2U]) << 8U | block[4U * i + 3U];
		for (ca::u32 i = 16U; i < 64U; ++i) {
			const ca::u32 near = ca::rotr(w[i - 15U], 7) ^ ca::rotr(w[i - 15U], 18) ^ w[i - 15U] >> 3U;
			const ca::u32 far = ca::rotr(w[i - 2U], 17) ^ ca::rotr(w[i - 2U], 19) ^ w[i - 2U] >> 10U;
			w[i] = w[i - 16U] + near + w[i - 7U] + far;
		}
		ca::u32 a = words[0];
		ca::u32 b = words[1];
		ca::u32 c = words[2];
		ca::u32 d = words[3];
		ca::u32 e = words[4];
		ca::u32 f = words[5];
		ca::u32 g = words[6];
		ca::u32 h = words[7];
		for (ca::u32 i = 0U; i < 64U; ++i) {
			const ca::u32 first = h + (ca::rotr(e, 6) ^ ca::rotr(e, 11) ^ ca::rotr(e, 25)) + ((e & f) ^ (~e & g)) + ROUND[i] + w[i];
			const ca::u32 second = (ca::rotr(a, 2) ^ ca::rotr(a, 13) ^ ca::rotr(a, 22)) + ((a & b) ^ (a & c) ^ (b & c));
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

} // namespace


ca::sha256::sha256(void) noexcept
: _words{START[0], START[1], START[2], START[3], START[4], START[5], START[6], START[7]}, _size{0U}, _block{} {
}

auto ca::sha256::add(const ca::span<const ca::byte> data) noexcept -> self& {

	const ca::byte* at = data.data();
	ca::usz left = data.size();
	const ca::usz held = static_cast<ca::usz>(_size % BLOCK);
	_size += left;
	if (held != 0U) {
		const ca::usz taken = left < BLOCK - held ? left : BLOCK - held;
		ca::copy_bytes(_block + held, at, taken);
		  at += taken;
		left -= taken;
		if (held + taken < BLOCK)
			return *this;
		compress(_words, _block);
	}
	for (; left >= BLOCK; left -= BLOCK) {
		compress(_words, at);
		at += BLOCK;
	}
	if (left != 0U)
		ca::copy_bytes(_block, at, left);
	return *this;
}

[[nodiscard]] auto ca::sha256::finish(void) noexcept -> digest_type {

	const ca::u64 bits = _size * 8U;
	ca::usz held = static_cast<ca::usz>(_size % BLOCK);
	_block[held++] = 0x80U;
	if (held > BLOCK - 8U) {
		while (held < BLOCK)
			_block[held++] = 0U;
		compress(_words, _block);
		held = 0U;
	}
	while (held < BLOCK - 8U)
		_block[held++] = 0U;
	for (ca::u32 i = 0U; i < 8U; ++i)
		_block[BLOCK - 8U + i] = static_cast<ca::byte>(bits >> (56U - 8U * i));
	compress(_words, _block);
	digest_type digest;
	for (ca::u32 i = 0U; i < 32U; ++i)
		digest[i] = static_cast<ca::byte>(_words[i / 4U] >> (24U - 8U * (i % 4U)));
	*this = self{};
	return digest;
}

[[nodiscard]] auto ca::sha256::of(const ca::span<const ca::byte> data) noexcept -> digest_type {

	self hash;
	hash.add(data);
	return hash.finish();
}
