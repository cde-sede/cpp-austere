// expect: exit 0
// link: libc
// What ca::tls::native does with secrets, with the secrets hidden (tests/tls/hidden.hpp): by itself
// this only checks results; under Valgrind (make constant-time) every branch and every address
// that depends on a secret is an error, in the very instructions the compiler made. Keys, scalars,
// seeds, primes, the secrets of the key schedule, and plaintext: both ciphers (AES-128-GCM by the
// CPU's instructions and without), the hash and the key schedule, X25519, P-256 (shares,
// agreements, ECDSA), Ed25519, RSA (loading a key, RSASSA-PSS), and the same through the table,
// from keys in DER. With an argument, it branches on a hidden byte instead: what the checker must
// report, or it checks nothing.
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/fill_bytes.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/tls/impl/aes128_gcm.hpp"
#include "5-collections/tls/impl/aes_instructions.hpp"
#include "5-collections/tls/impl/der_reader.hpp"
#include "5-collections/tls/impl/ecdsa.hpp"
#include "5-collections/tls/impl/ed25519.hpp"
#include "5-collections/tls/impl/key_schedule.hpp"
#include "5-collections/tls/impl/p256.hpp"
#include "5-collections/tls/impl/pem.hpp"
#include "5-collections/tls/impl/rsa.hpp"
#include "5-collections/tls/impl/x25519.hpp"
#include "5-collections/tls/native.hpp"
#include "tls/authority.hpp"
#include "tls/hidden.hpp"
#include "tls/rsa.hpp"

namespace {

	using bytes = ca::span<const ca::byte>;

	auto unhex(const ca::sv::str hex, ca::byte* const out) noexcept -> ca::usz {
		const auto digit = [](const char c) noexcept -> int { return c <= '9' ? c - '0' : c - 'a' + 10; };
		for (ca::usz i = 0U; i < hex.size() / 2U; ++i)
			out[i] = static_cast<ca::byte>(digit(hex[2U * i]) * 16 + digit(hex[2U * i + 1U]));
		return hex.size() / 2U;
	}

	[[nodiscard]] auto same(const ca::byte* const a, const ca::byte* const b, const ca::usz size) noexcept -> bool {
		for (ca::usz i = 0U; i < size; ++i)
			if (a[i] != b[i])
				return false;
		return true;
	}

	/* 32 bytes that are a scalar of every curve here, hidden. */
	auto secret(ca::byte* const out, const ca::byte first) noexcept -> void {
		for (ca::usz i = 0U; i < 32U; ++i)
			out[i] = static_cast<ca::byte>(first + 7U * i);
		out[0] = static_cast<ca::byte>(out[0] & 0x7fU);
		tls_test::hide(out, 32U);
	}

	const ca::byte NONCE[12] = {1U, 2U, 3U, 4U, 5U, 6U, 7U, 8U, 9U, 10U, 11U, 12U};
	const ca::byte HEADER[5] = {23U, 3U, 3U, 0U, 80U};

	/* Both ciphers through the table: the key and the plaintext hidden; what is sealed is public,
	   what is opened is not. Sizes around the blocks of both, and those AES takes four at once. */
	auto ciphers(const ca::tls::crypto& c) noexcept -> int {
		for (const ca::tls::cipher cipher : {ca::tls::cipher::aes_128_gcm, ca::tls::cipher::chacha20_poly1305}) {
			for (const ca::usz size : {0U, 1U, 15U, 16U, 17U, 63U, 64U, 65U, 200U}) {
				ca::byte key[32];
				ca::byte text[200];
				ca::byte plain[200];
				ca::byte tag[16];
				secret(key, 3U);
				for (ca::usz i = 0U; i < size; ++i)
					plain[i] = static_cast<ca::byte>(i * 3U);
				ca::copy_bytes(text, plain, size);
				tls_test::hide(text, size);
				ca::tls::aead_state state;
				if (!c.aead_begin(state, cipher, bytes{key, cipher == ca::tls::cipher::aes_128_gcm ? 16U : 32U}))
					return 10;
				if (!c.seal(state, NONCE, HEADER, ca::span<ca::byte>{text, size}, tag))
					return 11;
				tls_test::reveal(text, size);
				tls_test::reveal(tag);
				if (size != 0U && same(text, plain, size))
					return 12;
				if (!c.open(state, NONCE, HEADER, ca::span<ca::byte>{text, size}, tag))
					return 13;
				tls_test::reveal(text, size);
				if (!same(text, plain, size))
					return 14;
				tag[3] = static_cast<ca::byte>(tag[3] ^ 1U);
				if (c.open(state, NONCE, HEADER, ca::span<ca::byte>{text, size}, tag))
					return 15;
				c.aead_end(state);
			}
		}
		return 0;
	}

	/* AES-128-GCM both ways, whatever the CPU: with its instructions when it has them, without. */
	auto aes(void) noexcept -> int {
		for (const bool instructions : {false, true}) {
			if (instructions && !ca::tls::impl::has_aes_instructions())
				continue;
			ca::byte key[32];
			ca::byte text[100];
			ca::byte tag[16];
			secret(key, 5U);
			ca::fill_bytes(text, 0x61U, sizeof(text));
			tls_test::hide(text);
			ca::tls::impl::aes128_gcm cipher;
			cipher.begin(bytes{key, 16U}, instructions);
			cipher.seal(NONCE, HEADER, text, tag);
			tls_test::reveal(tag);
			if (!cipher.open(NONCE, HEADER, text, tag))
				return 20;
			tls_test::reveal(text);
			if (text[0] != 0x61U || text[99] != 0x61U)
				return 21;
		}
		return 0;
	}

	/* The hash of a secret, HMAC with a secret key, and the secrets of RFC 8446 7.1. */
	auto schedule(const ca::tls::crypto& c) noexcept -> int {
		ca::byte shared[32];
		secret(shared, 11U);
		ca::tls::impl::secret agreed;
		ca::copy_bytes(agreed._bytes, shared, 32U);
		const ca::tls::impl::secret handshake = ca::tls::impl::handshake_secret(c, agreed);
		const ca::tls::impl::secret traffic   = ca::tls::impl::derive_secret(c, handshake, "s hs traffic", ca::tls::impl::empty_hash(c));
		const ca::tls::impl::secret master    = ca::tls::impl::master_secret(c, handshake);
		ca::byte key[16];
		ca::tls::impl::expand_label(c, traffic, "key", {}, key);
		const ca::tls::impl::secret mac = ca::tls::impl::hmac(c, bytes{master._bytes}, bytes{key});
		ca::tls::impl::secret other = mac;
		const bool equal = ca::tls::impl::same_secret(mac, bytes{other._bytes});
		other._bytes[5]  = static_cast<ca::byte>(other._bytes[5] ^ 1U);
		const bool differs = !ca::tls::impl::same_secret(mac, bytes{other._bytes});
		return equal && differs ? 0 : 30;
	}

	/* X25519: both scalars hidden; the shares are public, what is agreed on is not. */
	auto montgomery(void) noexcept -> int {
		ca::byte a[32];
		ca::byte b[32];
		ca::byte share_a[32];
		ca::byte share_b[32];
		ca::byte one[32];
		ca::byte other[32];
		secret(a, 21U);
		secret(b, 99U);
		ca::tls::impl::x25519_share(a, share_a);
		ca::tls::impl::x25519_share(b, share_b);
		tls_test::reveal(share_a);
		tls_test::reveal(share_b);
		if (!ca::tls::impl::x25519(a, share_b, one) || !ca::tls::impl::x25519(b, share_a, other))
			return 40;
		tls_test::reveal(one);
		tls_test::reveal(other);
		return same(one, other, 32U) ? 0 : 41;
	}

	/* P-256: shares, agreements, and ECDSA with a hidden key. */
	auto weierstrass(void) noexcept -> int {
		ca::byte a[32];
		ca::byte b[32];
		ca::byte share_a[65];
		ca::byte share_b[65];
		ca::byte one[32];
		ca::byte other[32];
		secret(a, 33U);
		secret(b, 77U);
		if (!ca::tls::impl::p256_is_scalar(a) || !ca::tls::impl::p256_is_scalar(b))
			return 50;
		ca::tls::impl::p256_share(a, share_a);
		ca::tls::impl::p256_share(b, share_b);
		tls_test::reveal(share_a);
		tls_test::reveal(share_b);
		if (!ca::tls::impl::p256_agree(a, share_b, one) || !ca::tls::impl::p256_agree(b, share_a, other))
			return 51;
		tls_test::reveal(one);
		tls_test::reveal(other);
		if (!same(one, other, 32U))
			return 52;
		for (ca::usz size = 0U; size < 70U; size += 23U) {
			ca::byte content[70] = {};
			ca::byte signature[ca::tls::impl::ECDSA_P256_MAX];
			const ca::usz made = ca::tls::impl::ecdsa_p256_sign(a, bytes{content, size}, signature);
			if (made == 0U || !ca::tls::impl::ecdsa_p256_verify(share_a, bytes{content, size}, bytes{signature, made}))
				return 53;
		}
		return 0;
	}

	/* Ed25519 with a hidden seed. */
	auto edwards(void) noexcept -> int {
		ca::byte seed[32];
		ca::byte key[32];
		secret(seed, 55U);
		ca::tls::impl::ed25519_public(seed, key);
		tls_test::reveal(key);
		for (ca::usz size = 0U; size < 200U; size += 67U) {
			ca::byte content[200] = {};
			ca::byte signature[64];
			ca::tls::impl::ed25519_sign(seed, key, bytes{content, size}, signature);
			tls_test::reveal(signature);
			if (!ca::tls::impl::ed25519_verify(key, bytes{content, size}, signature))
				return 60;
		}
		return 0;
	}

	ca::byte DER[4096];

	/* RSA: the primes, their exponents and the coefficient hidden, on each size of key. */
	auto rsa(void) noexcept -> int {
		for (const tls_test::rsa_key& fixture : tls_test::RSA_KEYS) {
			const ca::usz size = unhex(fixture.pkcs1, DER);
			ca::tls::impl::der_reader whole{bytes{DER, size}};
			ca::tls::impl::der_reader fields{whole.element(ca::tls::impl::DER_SEQUENCE)};
			(void)fields.element(ca::tls::impl::DER_INTEGER);
			const bytes modulus  = fields.positive();
			const bytes exponent = fields.positive();
			(void)fields.positive();
			bytes parts[5];
			for (bytes& part : parts) {
				part = fields.positive();
				tls_test::hide(part.data(), part.size());
			}
			if (!fields.ok())
				return 70;
			ca::tls::impl::rsa_private key;
			if (!key.begin(modulus, exponent, parts[0], parts[1], parts[2], parts[3], parts[4]))
				return 71;
			const ca::byte content[3] = {1U, 2U, 3U};
			ca::byte salt[ca::tls::impl::RSA_SALT] = {9U};
			ca::byte signature[ca::tls::impl::RSA_MAX];
			tls_test::hide(salt);
			if (!key.sign_pss(content, salt, ca::span<ca::byte>{signature, key.size()}))
				return 72;
			tls_test::reveal(signature);
			if (!key.half().verify_pss(content, bytes{signature, key.size()}))
				return 73;
			key.end();
		}
		return 0;
	}

	/* The keys of the tests through the table, as servers have them: DER whose secret bytes are
	   hidden, loaded, then signed with. Of each number of an RSA key the first byte is left as it
	   is: DER has a number begin with a zero byte when its first bit is set, so reading one tells
	   that bit, and no more. Then the table's own key agreements. */
	auto loaded(const ca::tls::crypto& c) noexcept -> int {
		ca::sv::str pem{tls_test::CHAIN_KEY};
		const auto block = ca::tls::impl::next_pem(pem);
		if (!block)
			return 80;
		const auto size = ca::tls::impl::decode_base64(block->_base64, DER);
		if (!size || *size != 138U)
			return 81;
		tls_test::hide(DER + 36U, 32U);
		const auto key = c.load_key(bytes{DER, *size});
		if (!key)
			return 82;
		ca::byte signature[512];
		const ca::byte content[4] = {};
		const auto made = c.sign(*key, content, signature);
		c.free_key(*key);
		if (!made)
			return 83;
		tls_test::reveal(signature);
		ca::byte edwards[48] = {0x30U, 0x2eU, 0x02U, 0x01U, 0x00U, 0x30U, 0x05U, 0x06U, 0x03U, 0x2bU, 0x65U, 0x70U, 0x04U, 0x22U, 0x04U, 0x20U};
		secret(edwards + 16U, 17U);
		const auto other = c.load_key(edwards);
		if (!other)
			return 84;
		const auto again = c.sign(*other, content, signature);
		c.free_key(*other);
		tls_test::reveal(signature);
		if (!again || *again != 64U)
			return 85;
		for (const tls_test::rsa_key& fixture : tls_test::RSA_KEYS) {
			const ca::usz whole = unhex(fixture.pkcs8, DER);
			ca::tls::impl::der_reader outer{bytes{DER, whole}};
			ca::tls::impl::der_reader info{outer.element(ca::tls::impl::DER_SEQUENCE)};
			(void)info.element(ca::tls::impl::DER_INTEGER);
			(void)info.element(ca::tls::impl::DER_SEQUENCE);
			ca::tls::impl::der_reader inner{info.element(ca::tls::impl::DER_OCTET_STRING)};
			ca::tls::impl::der_reader fields{inner.element(ca::tls::impl::DER_SEQUENCE)};
			(void)fields.element(ca::tls::impl::DER_INTEGER);
			(void)fields.positive();
			(void)fields.positive();
			for (int i = 0; i < 6; ++i) {
				const bytes part = fields.positive();
				if (part.size() < 2U)
					return 90;
				tls_test::hide(part.data() + 1U, part.size() - 1U);
			}
			if (!fields.ok())
				return 91;
			const auto rsa = c.load_key(bytes{DER, whole});
			if (!rsa)
				return 92;
			const auto signed_with = c.sign(*rsa, content, signature);
			c.free_key(*rsa);
			tls_test::reveal(signature);
			if (!signed_with || *signed_with != static_cast<ca::usz>(fixture.bits + 7) / 8U)
				return 93;
		}
		ca::byte shares[2][65];
		ca::byte secrets[2][32];
		for (const ca::tls::group group : {ca::tls::group::x25519, ca::tls::group::secp256r1}) {
			const ca::usz width = group == ca::tls::group::x25519 ? 32U : 65U;
			const auto offered = c.offer(group, ca::span<ca::byte>{shares[0], width});
			if (!offered)
				return 86;
			if (!c.agree(group, bytes{shares[0], width}, ca::span<ca::byte>{shares[1], width}, secrets[1]))
				return 87;
			if (!c.complete(*offered, group, bytes{shares[1], width}, secrets[0]))
				return 88;
			tls_test::reveal(secrets);
			if (!same(secrets[0], secrets[1], 32U))
				return 89;
		}
		return 0;
	}

	/* What must be reported. */
	auto leak(void) noexcept -> int {
		volatile ca::byte bit = 1U;
		ca::byte hidden = bit;
		tls_test::hide(hidden);
		volatile int taken = 0;
		if (hidden != 0U)
			taken = 1;
		return taken - 1;
	}

} // namespace

auto main(const int count, const char* const* const) -> int {

	if (count > 1)
		return leak();
	ca::tls::native native;
	const ca::tls::crypto c = native.crypto();
	int failed = ciphers(c);
	if (failed == 0)
		failed = aes();
	if (failed == 0)
		failed = schedule(c);
	if (failed == 0)
		failed = montgomery();
	if (failed == 0)
		failed = weierstrass();
	if (failed == 0)
		failed = edwards();
	if (failed == 0)
		failed = rsa();
	if (failed == 0)
		failed = loaded(c);
	return failed;
}
