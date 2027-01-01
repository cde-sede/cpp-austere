#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/fill_bytes.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/der_reader.hpp"
#include "5-collections/tls/impl/disclosed.hpp"
#include "5-collections/tls/impl/ecdsa.hpp"
#include "5-collections/tls/impl/nist_curves.hpp"
#include "5-collections/tls/impl/sha256.hpp"
#include "5-collections/tls/impl/sha512.hpp"


namespace {

	constexpr ca::usz HASH = 32U;
	constexpr ca::usz BLOCK = 64U;

	/* r or s of a signature, which must be from 1 to the order less 1. */
	template <ca::usz N>
	[[nodiscard]] auto read_part(const ca::tls::impl::modulus<N>& order, ca::tls::impl::residue<N>& out, const ca::span<const ca::byte> digits) noexcept -> bool {

		if (digits.empty() || digits.size() > 8U * N)
			return false;
		ca::byte padded[8U * N] = {};
		ca::copy_bytes(padded + (8U * N - digits.size()), digits.data(), digits.size());
		return order.read(out, padded) && ca::tls::impl::modulus<N>::is_zero(out) == 0U;
	}

	/* Of a digest wider than the order, its first bytes count, as many as the order has
	   (FIPS 186-4 6.4). */
	template <ca::usz N>
	[[nodiscard]] auto verify(const ca::tls::impl::curve<N>& curve, const ca::span<const ca::byte> encoded, const ca::span<const ca::byte> hash, const ca::span<const ca::byte> signature) noexcept -> bool {

		using number = ca::tls::impl::residue<N>;
		 using point = ca::tls::impl::curve_point<N>;
		const ca::tls::impl::modulus<N>& order = curve.order();
		ca::tls::impl::der_reader outer{signature};
		ca::tls::impl::der_reader parts{outer.element(ca::tls::impl::DER_SEQUENCE)};
		number r;
		number s;
		const bool read = read_part(order, r, parts.positive()) && read_part(order, s, parts.positive());
		if (!read || !parts.ok() || !parts.empty() || !outer.ok() || !outer.empty())
			return false;
		point key;
		if (encoded.size() != 1U + 16U * N || encoded[0U] != 4U || !curve.read(key, encoded.data() + 1U))
			return false;
		number e;
		number inverse;
		number first;
		number second;
		order.reduce(e, hash.data(), hash.size() < 8U * N ? hash.size() : 8U * N);
		order.enter(inverse, s);
		order.invert(inverse, inverse);
		order.multiply(first, inverse, e);
		order.multiply(second, inverse, r);
		point ours;
		point theirs;
		curve.multiply(ours, first, curve.base());
		curve.multiply(theirs, second, key);
		curve.add(ours, ours, theirs);
		number x;
		number y;
		if (!curve.coordinates(x, y, ours))
			return false;
		ca::byte digits[8U * N];
		ca::tls::impl::modulus<N>::write(digits, x);
		order.reduce(x, digits, sizeof(digits));
		return ca::tls::impl::modulus<N>::same(x, r) != 0U;
	}

	/* HMAC with SHA-256 of first then second, under a key of 32 bytes. */
	auto authenticate(const ca::byte* const key, const ca::span<const ca::byte> first, const ca::span<const ca::byte> second, ca::byte* const out) noexcept -> void {

		ca::byte pad[BLOCK] = {};
		ca::copy_bytes(pad, key, HASH);
		for (ca::byte& b : pad)
			b = static_cast<ca::byte>(b ^ 0x36U);
		ca::tls::impl::sha256 hash;
		ca::byte inner[HASH];
		hash.begin();
		hash.add(pad);
		hash.add(first);
		hash.add(second);
		hash.end(inner);
		for (ca::byte& b : pad)
			b = static_cast<ca::byte>(b ^ 0x36U ^ 0x5cU);
		hash.begin();
		hash.add(pad);
		hash.add(inner);
		hash.end(ca::span<ca::byte>{out, HASH});
		ca::wipe_bytes(pad, sizeof(pad));
		ca::wipe_bytes(inner, sizeof(inner));
		ca::wipe_bytes(&hash, sizeof(hash));
	}

	/* An INTEGER of 32 bytes at out; how many bytes it took. */
	[[nodiscard]] auto write_part(ca::byte* const out, const ca::byte* const digits) noexcept -> ca::usz {

		ca::usz skipped = 0U;
		while (skipped < HASH - 1U && digits[skipped] == 0U)
			++skipped;
		const ca::usz padding = digits[skipped] >= 0x80U ? 1U : 0U;
		const ca::usz size = HASH - skipped + padding;
		out[0] = ca::tls::impl::DER_INTEGER;
		out[1] = static_cast<ca::byte>(size);
		out[2] = 0U;
		ca::copy_bytes(out + 2U + padding, digits + skipped, HASH - skipped);
		return 2U + size;
	}

} // namespace


/* The generator of RFC 6979 3.2: two words of state, moved on by HMAC, seeded with the key and
   the digest, hand out candidates until one is a scalar that gives a signature. */
[[nodiscard]] auto ca::tls::impl::ecdsa_p256_sign(const ca::span<const ca::byte> key, const ca::span<const ca::byte> content, const ca::span<ca::byte> signature) noexcept -> ca::usz {

	using number = ca::tls::impl::residue<4U>;
	const ca::tls::impl::curve<4U>& curve = ca::tls::impl::P256;
	const ca::tls::impl::modulus<4U>& order = curve.order();
	number d;
	if (signature.size() < ca::tls::impl::ECDSA_P256_MAX || !ca::tls::impl::disclosed(order.read(d, key.data())) || ca::tls::impl::disclosed(ca::tls::impl::modulus<4U>::is_zero(d)) != 0U)
		return 0U;
	ca::byte seed[1U + 2U * HASH];
	ca::tls::impl::sha256 hash;
	hash.begin();
	hash.add(content);
	hash.end(ca::span<ca::byte>{seed + 1U + HASH, HASH});
	number e;
	order.reduce(e, seed + 1U + HASH, HASH);
	ca::copy_bytes(seed + 1U, key.data(), HASH);
	ca::tls::impl::modulus<4U>::write(seed + 1U + HASH, e);
	ca::byte state[HASH];
	ca::byte mac_key[HASH] = {};
	ca::fill_bytes(state, 1U, sizeof(state));
	for (ca::byte round = 0U; round < 2U; ++round) {
		seed[0] = round;
		authenticate(mac_key, state, seed, mac_key);
		authenticate(mac_key, state, {}, state);
	}
	number r;
	number s;
	for (;;) {
		authenticate(mac_key, state, {}, state);
		number k;
		if (ca::tls::impl::disclosed(order.read(k, state)) && ca::tls::impl::disclosed(ca::tls::impl::modulus<4U>::is_zero(k)) == 0U) {
			ca::tls::impl::curve_point<4U> product;
			number x;
			number y;
			curve.multiply(product, k, curve.base());
			(void)curve.coordinates(x, y, product);
			ca::byte digits[HASH];
			ca::tls::impl::modulus<4U>::write(digits, x);
			order.reduce(r, digits, sizeof(digits));
			number inverse;
			order.enter(inverse, k);
			order.invert(inverse, inverse);
			order.enter(s, r);
			order.multiply(s, s, d);
			order.add(s, s, e);
			order.multiply(s, inverse, s);
			ca::wipe_bytes(&product, sizeof(product));
			ca::wipe_bytes(&inverse, sizeof(inverse));
			ca::wipe_bytes(&k, sizeof(k));
			ca::tls::impl::disclose(&r, sizeof(r));
			ca::tls::impl::disclose(&s, sizeof(s));
			if (ca::tls::impl::modulus<4U>::is_zero(r) == 0U && ca::tls::impl::modulus<4U>::is_zero(s) == 0U)
				break;
		}
		seed[0] = 0U;
		authenticate(mac_key, state, ca::span<const ca::byte>{seed, 1U}, mac_key);
		authenticate(mac_key, state, {}, state);
	}
	ca::byte digits[HASH];
	ca::usz size = 2U;
	ca::tls::impl::modulus<4U>::write(digits, r);
	size += write_part(signature.data() + size, digits);
	ca::tls::impl::modulus<4U>::write(digits, s);
	size += write_part(signature.data() + size, digits);
	signature[0U] = ca::tls::impl::DER_SEQUENCE;
	signature[1U] = static_cast<ca::byte>(size - 2U);
	ca::wipe_bytes(&d, sizeof(d));
	ca::wipe_bytes(seed, sizeof(seed));
	ca::wipe_bytes(state, sizeof(state));
	ca::wipe_bytes(mac_key, sizeof(mac_key));
	return size;
}

[[nodiscard]] auto ca::tls::impl::ecdsa_p256_verify(const ca::span<const ca::byte> point, const ca::span<const ca::byte> content, const ca::span<const ca::byte> signature) noexcept -> bool {

	ca::byte digest[HASH];
	ca::tls::impl::sha256 hash;
	hash.begin();
	hash.add(content);
	hash.end(digest);
	return verify(ca::tls::impl::P256, point, digest, signature);
}

[[nodiscard]] auto ca::tls::impl::ecdsa_p384_verify(const ca::span<const ca::byte> point, const ca::span<const ca::byte> content, const ca::span<const ca::byte> signature) noexcept -> bool {

	ca::byte digest[48];
	ca::tls::impl::sha512 hash;
	hash.begin_384();
	hash.add(content);
	hash.end(digest);
	return verify(ca::tls::impl::P384, point, digest, signature);
}

[[nodiscard]] auto ca::tls::impl::ecdsa_p256_verify_digest(const ca::span<const ca::byte> point, const ca::span<const ca::byte> digest, const ca::span<const ca::byte> signature) noexcept -> bool {
	return verify(ca::tls::impl::P256, point, digest, signature);
}

[[nodiscard]] auto ca::tls::impl::ecdsa_p384_verify_digest(const ca::span<const ca::byte> point, const ca::span<const ca::byte> digest, const ca::span<const ca::byte> signature) noexcept -> bool {
	return verify(ca::tls::impl::P384, point, digest, signature);
}
