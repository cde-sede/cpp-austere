#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "1-primitives/utility/opaque.hpp"
#include "5-collections/tls/impl/ed25519.hpp"
#include "5-collections/tls/impl/field25519.hpp"
#include "5-collections/tls/impl/modulus.hpp"
#include "5-collections/tls/impl/sha512.hpp"


namespace {

	constexpr ca::usz SIZE = 32U;
	constexpr ca::usz HASH = 64U;

	using element = ca::tls::impl::field25519;
	 using number = ca::tls::impl::residue<4U>;

	/* d of the curve -x^2 + y^2 = 1 + d x^2 y^2, twice d, and a square root of -1. */
	constexpr element D{{0x34dca135978a3U, 0x1a8283b156ebdU, 0x5e7a26001c029U, 0x739c663a03cbbU, 0x52036cee2b6ffU}};
	constexpr element D2{{0x69b9426b2f159U, 0x35050762add7aU, 0x3cf44c0038052U, 0x6738cc7407977U, 0x2406d9dc56dffU}};
	constexpr element ROOT{{0x61b274a0ea0b0U, 0x0d5a5fc8f189dU, 0x7ef5e9cbd0c60U, 0x78595a6804c9eU, 0x2b8324804fc1dU}};
	constexpr element ONE{{1U, 0U, 0U, 0U, 0U}};

	/* The order of the base point. */
	constexpr ca::tls::impl::modulus<4U> ORDER{number{{0x5812631a5cf5d3edU, 0x14def9dea2f79cd6U, 0x0000000000000000U, 0x1000000000000000U}}};

	/* (x / z, y / z), with t = x y / z (RFC 8032 5.1.4). */
	struct point final {
			using self = point;

			element _x;
			element _y;
			element _z;
			element _t;
	}; // struct point

	constexpr point BASE{
		element{{0x62d608f25d51aU, 0x412a4b4f6592aU, 0x75b7171a4b31dU, 0x1ff60527118feU, 0x216936d3cd6e5U}},
		element{{0x6666666666658U, 0x4ccccccccccccU, 0x1999999999999U, 0x3333333333333U, 0x6666666666666U}},
		ONE,
		element{{0x68ab3a5b7dda3U, 0x00eea2a5eadbbU, 0x2af8df483c27eU, 0x332b375274732U, 0x67875f0fd78b7U}},
	};

	constexpr point NEUTRAL{element{}, ONE, ONE, element{}};

	/* One sequence for every pair of points, the same twice included. */
	auto add(point& out, const point& p, const point& q) noexcept -> void {

		element a{};
		element b{};
		element c{};
		element d{};
		element e{};
		element f{};
		element g{};
		element h{};
		element::subtract(a, p._y, p._x);
		element::subtract(e, q._y, q._x);
		element::multiply(a, a, e);
		element::add(b, p._y, p._x);
		element::add(e, q._y, q._x);
		element::multiply(b, b, e);
		element::multiply(c, p._t, q._t);
		element::multiply(c, c, D2);
		element::multiply(d, p._z, q._z);
		element::add(d, d, d);
		element::subtract(e, b, a);
		element::subtract(f, d, c);
		element::add(g, d, c);
		element::add(h, b, a);
		element::multiply(out._x, e, f);
		element::multiply(out._y, g, h);
		element::multiply(out._t, e, h);
		element::multiply(out._z, f, g);
	}

	auto twice(point& out, const point& p) noexcept -> void {

		element a{};
		element b{};
		element c{};
		element e{};
		element f{};
		element g{};
		element h{};
		element::multiply(a, p._x, p._x);
		element::multiply(b, p._y, p._y);
		element::multiply(c, p._z, p._z);
		element::add(c, c, c);
		element::add(h, a, b);
		element::add(e, p._x, p._y);
		element::multiply(e, e, e);
		element::subtract(e, h, e);
		element::subtract(g, a, b);
		element::add(f, c, g);
		element::multiply(out._x, e, f);
		element::multiply(out._y, g, h);
		element::multiply(out._t, e, h);
		element::multiply(out._z, f, g);
	}

	/* scalar, under the order, times p: four doubles and one sum per four bits, the sum's operand
	   read from all sixteen it can be. */
	auto multiply(point& out, const number& scalar, const point& p) noexcept -> void {

		point table[16];
		table[0] = NEUTRAL;
		table[1] = p;
		for (ca::usz i = 2U; i < 16U; ++i)
			add(table[i], table[i - 1U], p);
		point sum = NEUTRAL;
		for (ca::usz digit = 64U; digit-- != 0U;) {
			for (int i = 0; i < 4; ++i)
				twice(sum, sum);
			const ca::u64 four = scalar._limbs[digit / 16U] >> (4U * (digit % 16U)) & 15U;
			point chosen = NEUTRAL;
			for (ca::u64 i = 1U; i < 16U; ++i) {
				const ca::u64 difference = i ^ four;
				const ca::u64 here = ca::opaque(((difference | (0U - difference)) >> 63U) - 1U);
				const ca::u64* const from = table[i]._x._limbs;
				ca::u64* const to = chosen._x._limbs;
				for (ca::usz limb = 0U; limb < 20U; ++limb)
					to[limb] = (to[limb] & ~here) | (from[limb] & here);
			}
			add(sum, sum, chosen);
			ca::wipe_bytes(&chosen, sizeof(chosen));
		}
		out = sum;
		ca::wipe_bytes(table, sizeof(table));
		ca::wipe_bytes(&sum, sizeof(sum));
	}

	static_assert(sizeof(point) == 20U * sizeof(ca::u64));

	/* The 32 bytes of a point: y, and in the top bit the lowest of x (RFC 8032 5.1.2). */
	auto encode(ca::byte* const bytes, const point& p) noexcept -> void {

		element inverse{};
		element x{};
		element y{};
		ca::byte low[SIZE];
		element::invert(inverse, p._z);
		element::multiply(x, p._x, inverse);
		element::multiply(y, p._y, inverse);
		element::store(low, x);
		element::store(bytes, y);
		bytes[SIZE - 1U] = static_cast<ca::byte>(bytes[SIZE - 1U] | (low[0] & 1U) << 7U);
		ca::wipe_bytes(&inverse, sizeof(inverse));
		ca::wipe_bytes(&x, sizeof(x));
		ca::wipe_bytes(low, sizeof(low));
	}

	[[nodiscard]] auto same(const element& a, const element& b) noexcept -> bool {

		ca::byte first[SIZE];
		ca::byte second[SIZE];
		element::store(first, a);
		element::store(second, b);
		ca::byte different = 0U;
		for (ca::usz i = 0U; i < SIZE; ++i)
			different |= static_cast<ca::byte>(first[i] ^ second[i]);
		return different == 0U;
	}

	/* The point 32 bytes name (RFC 8032 5.1.3); false when y is not under the prime or no x goes
	   with it. Of public points only: its time depends on them. */
	[[nodiscard]] auto decode(point& out, const ca::byte* const bytes) noexcept -> bool {

		element y{};
		element::load(y, bytes);
		ca::byte again[SIZE];
		element::store(again, y);
		ca::byte different = static_cast<ca::byte>((again[SIZE - 1U] ^ bytes[SIZE - 1U]) & 0x7fU);
		for (ca::usz i = 0U; i < SIZE - 1U; ++i)
			different |= static_cast<ca::byte>(again[i] ^ bytes[i]);
		if (different != 0U)
			return false;
		element u{};
		element v{};
		element v3{};
		element x{};
		element check{};
		element::multiply(u, y, y);
		element::multiply(v, u, D);
		element::subtract(u, u, ONE);
		element::add(v, v, ONE);
		element::multiply(v3, v, v);
		element::multiply(v3, v3, v);
		element::multiply(x, v3, v3);
		element::multiply(x, x, v);
		element::multiply(x, x, u);
		element::power_252_3(x, x);
		element::multiply(x, x, v3);
		element::multiply(x, x, u);
		element::multiply(check, x, x);
		element::multiply(check, check, v);
		if (!same(check, u)) {
			element negative{};
			element::subtract(negative, element{}, u);
			if (!same(check, negative))
				return false;
			element::multiply(x, x, ROOT);
		}
		ca::byte low[SIZE];
		element::store(low, x);
		const ca::byte sign = static_cast<ca::byte>(bytes[SIZE - 1U] >> 7U);
		if (same(x, element{}) && sign != 0U)
			return false;
		if ((low[0] & 1U) != sign)
			element::subtract(x, element{}, x);
		out._x = x;
		out._y = y;
		out._z = ONE;
		element::multiply(out._t, x, y);
		return true;
	}

	/* The number size little-endian bytes spell, modulo the order. */
	auto reduce(number& out, const ca::byte* const bytes, const ca::usz size) noexcept -> void {

		ca::byte reversed[HASH];
		for (ca::usz i = 0U; i < size; ++i)
			reversed[i] = bytes[size - 1U - i];
		ORDER.reduce(out, reversed, size);
		ca::wipe_bytes(reversed, sizeof(reversed));
	}

	/* The secret scalar of a seed, reduced, and what the numbers used once are derived from: the
	   two halves of the seed's hash (RFC 8032 5.1.5). */
	auto derive(number& scalar, ca::byte* const prefix, const ca::span<const ca::byte> seed) noexcept -> void {

		ca::byte digest[HASH];
		ca::tls::impl::sha512 hash;
		hash.begin();
		hash.add(seed);
		hash.end(digest);
		        digest[0] = static_cast<ca::byte>(digest[0] & 0xf8U);
		digest[SIZE - 1U] = static_cast<ca::byte>((digest[SIZE - 1U] & 0x7fU) | 0x40U);
		reduce(scalar, digest, SIZE);
		ca::copy_bytes(prefix, digest + SIZE, SIZE);
		ca::wipe_bytes(digest, sizeof(digest));
		ca::wipe_bytes(&hash, sizeof(hash));
	}

	/* The hash of three parts, modulo the order. */
	auto hashed(number& out, const ca::span<const ca::byte> first, const ca::span<const ca::byte> second, const ca::span<const ca::byte> third) noexcept -> void {

		ca::byte digest[HASH];
		ca::tls::impl::sha512 hash;
		hash.begin();
		hash.add(first);
		hash.add(second);
		hash.add(third);
		hash.end(digest);
		reduce(out, digest, HASH);
		ca::wipe_bytes(digest, sizeof(digest));
		ca::wipe_bytes(&hash, sizeof(hash));
	}

} // namespace


auto ca::tls::impl::ed25519_public(const ca::span<const ca::byte> seed, const ca::span<ca::byte> key) noexcept -> void {

	number scalar;
	ca::byte prefix[SIZE];
	point product;
	derive(scalar, prefix, seed);
	multiply(product, scalar, BASE);
	encode(key.data(), product);
	ca::wipe_bytes(&scalar, sizeof(scalar));
	ca::wipe_bytes(prefix, sizeof(prefix));
	ca::wipe_bytes(&product, sizeof(product));
}

auto ca::tls::impl::ed25519_sign(const ca::span<const ca::byte> seed, const ca::span<const ca::byte> key, const ca::span<const ca::byte> content, const ca::span<ca::byte> signature) noexcept -> void {

	number scalar;
	number once;
	number challenge;
	ca::byte prefix[SIZE];
	point product;
	derive(scalar, prefix, seed);
	hashed(once, ca::span<const ca::byte>{prefix, SIZE}, content, {});
	multiply(product, once, BASE);
	encode(signature.data(), product);
	hashed(challenge, ca::span<const ca::byte>{signature.data(), SIZE}, key.prefix(SIZE), content);
	ORDER.enter(challenge, challenge);
	ORDER.multiply(challenge, challenge, scalar);
	ORDER.add(challenge, challenge, once);
	ca::byte digits[SIZE];
	ca::tls::impl::modulus<4U>::write(digits, challenge);
	for (ca::usz i = 0U; i < SIZE; ++i)
		signature[SIZE + i] = digits[SIZE - 1U - i];
	ca::wipe_bytes(&scalar, sizeof(scalar));
	ca::wipe_bytes(&once, sizeof(once));
	ca::wipe_bytes(prefix, sizeof(prefix));
	ca::wipe_bytes(&product, sizeof(product));
}

[[nodiscard]] auto ca::tls::impl::ed25519_verify(const ca::span<const ca::byte> key, const ca::span<const ca::byte> content, const ca::span<const ca::byte> signature) noexcept -> bool {

	if (key.size() != SIZE || signature.size() != 2U * SIZE)
		return false;
	ca::byte digits[SIZE];
	for (ca::usz i = 0U; i < SIZE; ++i)
		digits[i] = signature[2U * SIZE - 1U - i];
	number s;
	point theirs;
	if (!ORDER.read(s, digits) || !decode(theirs, key.data()))
		return false;
	number challenge;
	hashed(challenge, signature.prefix(SIZE), key, content);
	element::subtract(theirs._x, element{}, theirs._x);
	element::subtract(theirs._t, element{}, theirs._t);
	point ours;
	multiply(ours, s, BASE);
	multiply(theirs, challenge, theirs);
	add(ours, ours, theirs);
	ca::byte expected[SIZE];
	encode(expected, ours);
	ca::byte different = 0U;
	for (ca::usz i = 0U; i < SIZE; ++i)
		different |= static_cast<ca::byte>(expected[i] ^ signature[i]);
	return different == 0U;
}
