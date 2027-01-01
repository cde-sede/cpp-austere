// expect: exit 0
// ca::tls::native alone, against published vectors (tests/tls/vectors_*.hpp, written by
// tooling/gen_crypto_vectors.py): SHA-256, SHA-384 and SHA-512 on NIST's messages, whole, in
// pieces of every size up to 130 and from a copied state; ChaCha20-Poly1305 on Wycheproof's and
// AES-128-GCM on Wycheproof's and NIST's, sealing, opening, and refusing the forgeries; X25519 and
// P-256's agreement on Wycheproof's, products of small order and points off the curve refused;
// ECDSA on P-256 and P-384 and Ed25519 on Wycheproof's signatures, the bad ones refused. AES both
// ways, on logic and on the CPU's instructions when it has them: the blocks of FIPS 197, the
// vectors, and the two against each other on every size up to 700. Signing: the examples of
// RFC 6979 A.2.5 and RFC 8032 7.1, and signatures of every size of content verified, a changed
// one refused; RSA on Wycheproof's signatures, RSASSA-PSS and RSASSA-PKCS1-v1_5, and on keys of
// 2048, 3072, 4096 and 2049 bits (tests/tls/rsa.hpp) what OpenSSL signed with them; an INTEGER of a signature with a zero byte it does not need, and the neutral
// point written with a y over the prime as a key, refused. Then the table: both sides of an agreement on each group, in one step and in two;
// keys loaded from PKCS #8, SEC 1 and PKCS #1 and what they sign, RSA's signatures different each
// time and all verified; keys cut short, keys whose fields do not go together and keys of another
// kind or size refused. Certificates: the chains of x509-limbo, each judged for its name at its
// time, with limbo's verdict but where ca is known to differ; the test authority's
// (tests/tls/authority.hpp, tests/tls/rsa.hpp) through the table, good ones and each kind of bad
// one with its alert, chains made each to be judged one way (tests/tls/chains.hpp), at the first and last seconds they are valid and those around, cut short
// and changed; the keys they give, and what those
// verify; addresses as text.
#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/tls/impl/aes128.hpp"
#include "5-collections/tls/impl/aes128_gcm.hpp"
#include "5-collections/tls/impl/aes_instructions.hpp"
#include "5-collections/tls/impl/certificate.hpp"
#include "5-collections/tls/impl/certificate_store.hpp"
#include "5-collections/tls/impl/ecdsa.hpp"
#include "5-collections/tls/impl/ed25519.hpp"
#include "5-collections/tls/impl/p256.hpp"
#include "5-collections/tls/impl/pem.hpp"
#include "5-collections/tls/impl/rsa.hpp"
#include "5-collections/tls/impl/sha512.hpp"
#include "5-collections/tls/impl/x25519.hpp"
#include "5-collections/tls/native.hpp"
#include "tls/vectors_aes128_gcm.hpp"
#include "tls/vectors_chacha20_poly1305.hpp"
#include "tls/vectors_ecdsa_p256.hpp"
#include "tls/vectors_ecdsa_p384.hpp"
#include "tls/vectors_ed25519.hpp"
#include "tls/authority.hpp"
#include "tls/chains.hpp"
#include "tls/rsa.hpp"
#include "tls/vectors_p256.hpp"
#include "tls/vectors_rsa_pkcs1.hpp"
#include "tls/vectors_rsa_pss.hpp"
#include "tls/vectors_sha256.hpp"
#include "tls/vectors_sha384.hpp"
#include "tls/vectors_sha512.hpp"
#include "tls/vectors_x25519.hpp"
#include "tls/vectors_x509.hpp"

namespace {

	/* The bytes hex spells, into out; how many. */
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

	ca::byte MESSAGE[tls_test::SHA512_LONGEST + 1U];

	static_assert(tls_test::SHA256_LONGEST <= tls_test::SHA512_LONGEST && tls_test::SHA384_LONGEST <= tls_test::SHA512_LONGEST);
	static_assert(tls_test::ECDSA_P256_LONGEST <= tls_test::SHA512_LONGEST && tls_test::ECDSA_P384_LONGEST <= tls_test::SHA512_LONGEST && tls_test::ED25519_LONGEST <= tls_test::SHA512_LONGEST);

	auto hashes(const ca::tls::crypto& c) noexcept -> int {
		for (const tls_test::sha256_vector& v : tls_test::SHA256_VECTORS) {
			const ca::usz size = unhex(v.message, MESSAGE);
			ca::byte expected[32];
			ca::byte digest[32];
			unhex(v.digest, expected);
			ca::tls::sha256_state state;
			c.sha256_begin(state);
			c.sha256_add(state, ca::span<const ca::byte>{MESSAGE, size});
			c.sha256_end(state, digest);
			if (!same(digest, expected, 32U))
				return 10;
			for (ca::usz piece = 1U; piece <= 130U; piece += size > 1000U ? 43U : 1U) {
				c.sha256_begin(state);
				for (ca::usz at = 0U; at < size; at += piece)
					c.sha256_add(state, ca::span<const ca::byte>{MESSAGE + at, size - at < piece ? size - at : piece});
				ca::tls::sha256_state copy = state;
				c.sha256_end(copy, digest);
				if (!same(digest, expected, 32U))
					return 11;
				c.sha256_end(state, digest);
				if (!same(digest, expected, 32U))
					return 12;
			}
		}
		return 0;
	}

	/* Every vector of a cipher through the table. */
	template <typename V, ca::usz N>
	auto sealed(const ca::tls::crypto& c, const ca::tls::cipher cipher, const V (&vectors)[N]) noexcept -> int {
		constexpr ca::usz longest = 514U;
		static_assert(tls_test::CHACHA20_POLY1305_LONGEST < longest && tls_test::AES128_GCM_LONGEST < longest);
		for (const V& v : vectors) {
			ca::byte key[32];
			ca::byte nonce[12];
			ca::byte header[longest];
			ca::byte text[longest];
			ca::byte sealed[longest];
			ca::byte work[longest];
			ca::byte tag[16];
			ca::byte made[16];
			const ca::span<const ca::byte> secret{key, unhex(v.key, key)};
			unhex(v.nonce, nonce);
			const ca::span<const ca::byte> authenticated{header, unhex(v.header, header)};
			unhex(v.text, text);
			const ca::usz size = unhex(v.sealed, sealed);
			unhex(v.tag, tag);
			ca::tls::aead_state state;
			if (!c.aead_begin(state, cipher, secret))
				return 20;
			if (v.valid) {
				ca::copy_bytes(work, text, size);
				if (!c.seal(state, nonce, authenticated, ca::span<ca::byte>{work, size}, made) || !same(work, sealed, size) || !same(made, tag, 16U))
					return 21;
			}
			ca::copy_bytes(work, sealed, size);
			const auto opened = c.open(state, nonce, authenticated, ca::span<ca::byte>{work, size}, tag);
			if (v.valid ? !opened || !same(work, text, size) : opened || opened.error() != ca::errc::invalid_argument || !same(work, sealed, size))
				return 22;
			c.aead_end(state);
			if (state._bytes[0] != 0U || state._bytes[31] != 0U)
				return 23;
		}
		return 0;
	}

	/* AES-128 one way: the blocks of FIPS 197 (appendices B and C.1), several at once as one by
	   one, then every vector. */
	auto aes(const bool instructions) noexcept -> int {
		ca::tls::impl::aes128 cipher;
		ca::byte key[16];
		ca::byte block[16];
		ca::byte expected[16];
		unhex("2b7e151628aed2a6abf7158809cf4f3c", key);
		unhex("3243f6a8885a308d313198a2e0370734", block);
		unhex("3925841d02dc09fbdc118597196a0b32", expected);
		cipher.begin(key, instructions);
		cipher.encrypt(block, block);
		if (!same(block, expected, 16U))
			return 60;
		unhex("000102030405060708090a0b0c0d0e0f", key);
		unhex("00112233445566778899aabbccddeeff", block);
		unhex("69c4e0d86a7b0430d8cdb78070b4c55a", expected);
		cipher.begin(key, instructions);
		cipher.encrypt(block, block);
		if (!same(block, expected, 16U))
			return 61;
		ca::byte many[11U * 16U];
		ca::byte each[11U * 16U];
		for (ca::usz i = 0U; i < sizeof(many); ++i)
			many[i] = static_cast<ca::byte>(i * 7U + 3U);
		for (ca::usz count = 1U; count <= 11U; ++count) {
			for (ca::usz i = 0U; i < count; ++i)
				cipher.encrypt(ca::span<const ca::byte>{many + 16U * i, 16U}, ca::span<ca::byte>{each + 16U * i, 16U});
			ca::byte all[11U * 16U];
			cipher.encrypt(ca::span<const ca::byte>{many, 16U * count}, ca::span<ca::byte>{all, 16U * count});
			if (!same(all, each, 16U * count))
				return 62;
		}
		for (const tls_test::aes128_gcm_vector& v : tls_test::AES128_GCM_VECTORS) {
			ca::byte nonce[12];
			ca::byte header[514];
			ca::byte text[514];
			ca::byte sealed[514];
			ca::byte tag[16];
			ca::byte made[16];
			unhex(v.key, key);
			unhex(v.nonce, nonce);
			const ca::span<const ca::byte> authenticated{header, unhex(v.header, header)};
			unhex(v.text, text);
			const ca::usz size = unhex(v.sealed, sealed);
			unhex(v.tag, tag);
			ca::tls::impl::aes128_gcm gcm;
			gcm.begin(key, instructions);
			if (v.valid) {
				ca::byte work[514];
				ca::copy_bytes(work, text, size);
				gcm.seal(nonce, authenticated, ca::span<ca::byte>{work, size}, made);
				if (!same(work, sealed, size) || !same(made, tag, 16U))
					return 63;
			}
			if (gcm.open(nonce, authenticated, ca::span<ca::byte>{sealed, size}, tag) != v.valid || (v.valid && !same(sealed, text, size)))
				return 64;
		}
		return 0;
	}

	/* What logic seals, the instructions seal the same, and open. */
	auto aes_both(void) noexcept -> int {
		ca::byte key[16];
		ca::byte nonce[12];
		ca::byte header[64];
		ca::byte plain[700];
		for (ca::usz size = 0U; size <= sizeof(plain); ++size) {
			for (ca::usz i = 0U; i < sizeof(key); ++i)
				key[i] = static_cast<ca::byte>(size * 31U + i * 17U);
			for (ca::usz i = 0U; i < sizeof(nonce); ++i)
				nonce[i] = static_cast<ca::byte>(size * 13U + i * 29U);
			for (ca::usz i = 0U; i < sizeof(header); ++i)
				header[i] = static_cast<ca::byte>(size + i * 5U);
			for (ca::usz i = 0U; i < size; ++i)
				plain[i] = static_cast<ca::byte>(size * 3U + i * 11U);
			const ca::span<const ca::byte> authenticated{header, size % sizeof(header)};
			ca::tls::impl::aes128_gcm logic;
			ca::tls::impl::aes128_gcm fast;
			logic.begin(key, false);
			fast.begin(key, true);
			ca::byte one[700];
			ca::byte other[700];
			ca::byte tag[16];
			ca::byte same_tag[16];
			ca::copy_bytes(one, plain, size);
			ca::copy_bytes(other, plain, size);
			logic.seal(nonce, authenticated, ca::span<ca::byte>{one, size}, tag);
			fast.seal(nonce, authenticated, ca::span<ca::byte>{other, size}, same_tag);
			if (!same(one, other, size) || !same(tag, same_tag, 16U))
				return 70;
			if (!fast.open(nonce, authenticated, ca::span<ca::byte>{one, size}, tag) || !logic.open(nonce, authenticated, ca::span<ca::byte>{other, size}, tag) || !same(one, plain, size) || !same(other, plain, size))
				return 71;
			tag[size % 16U] = static_cast<ca::byte>(tag[size % 16U] ^ 0x80U);
			if (fast.open(nonce, authenticated, ca::span<ca::byte>{one, size}, tag) || logic.open(nonce, authenticated, ca::span<ca::byte>{other, size}, tag))
				return 72;
		}
		return 0;
	}

	auto products(void) noexcept -> int {
		for (const tls_test::x25519_vector& v : tls_test::X25519_VECTORS) {
			ca::byte scalar[32];
			ca::byte point[32];
			ca::byte expected[32];
			ca::byte product[32];
			unhex(v.scalar, scalar);
			unhex(v.point, point);
			unhex(v.product, expected);
			if (ca::tls::impl::x25519(scalar, point, product) == v.zero)
				return 30;
			if (!same(product, expected, 32U))
				return 31;
		}
		return 0;
	}

	auto agreements(const ca::tls::crypto& c) noexcept -> int {
		ca::byte share[32];
		ca::byte other[32];
		ca::byte secret[32];
		ca::byte theirs[32];
		ca::byte peer[32] = {9U};
		if (!c.agree(ca::tls::group::x25519, peer, share, secret) || !same(share, secret, 32U))
			return 40;
		if (!c.agree(ca::tls::group::x25519, peer, other, theirs) || same(share, other, 32U))
			return 41;
		peer[0] = 0U;
		const auto nothing = c.agree(ca::tls::group::x25519, peer, share, secret);
		if (nothing || nothing.error() != ca::errc::invalid_argument)
			return 42;
		const auto offered = c.offer(ca::tls::group::x25519, share);
		if (!offered || !c.agree(ca::tls::group::x25519, share, other, theirs) || !c.complete(*offered, ca::tls::group::x25519, other, secret) || !same(secret, theirs, 32U))
			return 43;
		if (c.complete(*offered, ca::tls::group::x25519, peer, secret))
			return 44;
		c.free_key(*offered);
		c.free_key(nullptr);
		return 0;
	}

	/* SHA-384 (wide 48) or SHA-512 (wide 64). */
	template <typename V, ca::usz N>
	auto wide_hashes(const V (&vectors)[N], const ca::usz wide) noexcept -> int {
		for (const V& v : vectors) {
			const ca::usz size = unhex(v.message, MESSAGE);
			ca::byte expected[64];
			ca::byte digest[64];
			unhex(v.digest, expected);
			ca::tls::impl::sha512 hash;
			const auto begin = [&hash, wide](void) noexcept -> void { wide == 48U ? hash.begin_384() : hash.begin(); };
			begin();
			hash.add(ca::span<const ca::byte>{MESSAGE, size});
			hash.end(ca::span<ca::byte>{digest, wide});
			if (!same(digest, expected, wide))
				return 80;
			for (ca::usz piece = 1U; piece <= 130U; piece += size > 1000U ? 43U : 1U) {
				begin();
				for (ca::usz at = 0U; at < size; at += piece)
					hash.add(ca::span<const ca::byte>{MESSAGE + at, size - at < piece ? size - at : piece});
				ca::tls::impl::sha512 copy = hash;
				copy.end(ca::span<ca::byte>{digest, wide});
				if (!same(digest, expected, wide))
					return 81;
				hash.end(ca::span<ca::byte>{digest, wide});
				if (!same(digest, expected, wide))
					return 82;
			}
		}
		return 0;
	}

	auto p256_products(void) noexcept -> int {
		ca::byte scalar[32] = {};
		ca::byte share[133];
		ca::byte expected[65];
		ca::byte product[32];
		scalar[31] = 1U;
		ca::tls::impl::p256_share(scalar, ca::span<ca::byte>{share, 65U});
		unhex("046b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c2964fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5", expected);
		if (!same(share, expected, 65U) || !ca::tls::impl::p256_is_scalar(scalar))
			return 90;
		scalar[31] = 0U;
		if (ca::tls::impl::p256_is_scalar(scalar))
			return 91;
		unhex("ffffffff00000000ffffffffffffffffbce6faada7179e84f3b9cac2fc632551", scalar);
		if (ca::tls::impl::p256_is_scalar(scalar))
			return 92;
		scalar[31] = 0x50U;
		if (!ca::tls::impl::p256_is_scalar(scalar))
			return 93;
		for (const tls_test::p256_vector& v : tls_test::P256_VECTORS) {
			unhex(v.scalar, scalar);
			if (ca::sv::str{v.share}.size() > 2U * sizeof(share))
				return 94;
			const ca::usz size = unhex(v.share, share);
			unhex(v.shared, expected);
			if (ca::tls::impl::p256_agree(scalar, ca::span<const ca::byte>{share, size}, product) != v.valid)
				return 95;
			if (v.valid && !same(product, expected, 32U))
				return 96;
		}
		return 0;
	}

	/* Every vector of a way to sign through verify, which takes a key, a content and a signature. */
	template <typename V, ca::usz N, typename F>
	auto verified(const V (&vectors)[N], const F verify) noexcept -> int {
		for (const V& v : vectors) {
			ca::byte key[97];
			ca::byte signature[tls_test::SHA512_LONGEST];
			const ca::span<const ca::byte> point{key, unhex(v.key, key)};
			const ca::span<const ca::byte> content{MESSAGE, unhex(v.message, MESSAGE)};
			const bool taken = verify(point, content, ca::span<const ca::byte>{signature, unhex(v.signature, signature)});
			if (!v.either && taken != v.valid)
				return 110;
		}
		return 0;
	}

	auto signing(void) noexcept -> int {
		ca::byte key[32];
		ca::byte share[65];
		ca::byte signature[ca::tls::impl::ECDSA_P256_MAX];
		ca::byte expected[ca::tls::impl::ECDSA_P256_MAX];
		unhex("c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721", key);
		ca::tls::impl::p256_share(key, share);
		const ca::span<const ca::byte> sample{reinterpret_cast<const ca::byte*>("sample"), 6U};
		const ca::usz size = unhex("3046022100efd48b2aacb6a8fd1140dd9cd45e81d69d2c877b56aaf991c34d0ea84eaf3716022100f7cb1c942d657c41d436c7a1b6e29f65f3e900dbb9aff4064dc4ab2f843acda8", expected);
		if (ca::tls::impl::ecdsa_p256_sign(key, sample, signature) != size || !same(signature, expected, size))
			return 120;
		if (ca::tls::impl::ecdsa_p256_sign(key, sample, ca::span<ca::byte>{signature, ca::tls::impl::ECDSA_P256_MAX - 1U}) != 0U)
			return 121;
		ca::byte seed[32];
		ca::byte owner[32];
		ca::byte twice[64];
		ca::byte known[64];
		unhex("9d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", seed);
		unhex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", known);
		ca::tls::impl::ed25519_public(seed, owner);
		if (!same(owner, known, 32U))
			return 122;
		unhex("e5564300c360ac729086e2cc806e828a84877f1eb8e5d974d873e065224901555fb8821590a33bacc61e39701cf9b46bd25bf5f0595bbe24655141438e7a100b", known);
		ca::tls::impl::ed25519_sign(seed, owner, {}, twice);
		if (!same(twice, known, 64U))
			return 123;
		ca::byte neutral[64] = {1U};
		ca::byte identity[32] = {1U};
		if (!ca::tls::impl::ed25519_verify(identity, sample, neutral))
			return 129;
		unhex("eeffffffffffffffffffffffffffffffffffffffffffffffffffffffffffff7f", identity);
		if (ca::tls::impl::ed25519_verify(identity, sample, neutral))
			return 119;
		ca::usz padding = 0U;
		for (ca::usz length = 0U; length <= 300U; ++length) {
			for (ca::usz i = 0U; i < length; ++i)
				MESSAGE[i] = static_cast<ca::byte>(length * 7U + i * 13U);
			for (ca::usz i = 0U; i < 32U; ++i) {
				key[i] = static_cast<ca::byte>(length * 5U + i * 3U + 1U);
				seed[i] = static_cast<ca::byte>(length * 11U + i * 17U);
			}
			const ca::span<const ca::byte> content{MESSAGE, length};
			ca::tls::impl::p256_share(key, share);
			const ca::usz made = ca::tls::impl::ecdsa_p256_sign(key, content, signature);
			if (made == 0U || !ca::tls::impl::ecdsa_p256_verify(share, content, ca::span<const ca::byte>{signature, made}))
				return 124;
			if (signature[3] == 32U) {
				ca::byte padded[ca::tls::impl::ECDSA_P256_MAX + 1U] = {0x30U, static_cast<ca::byte>(signature[1] + 1U), 2U, 33U, 0U};
				ca::copy_bytes(padded + 5U, signature + 4U, made - 4U);
				if (ca::tls::impl::ecdsa_p256_verify(share, content, ca::span<const ca::byte>{padded, made + 1U}))
					return 128;
				++padding;
			}
			signature[made - 1U - length % 30U] = static_cast<ca::byte>(signature[made - 1U - length % 30U] ^ 4U);
			if (ca::tls::impl::ecdsa_p256_verify(share, content, ca::span<const ca::byte>{signature, made}))
				return 125;
			ca::tls::impl::ed25519_public(seed, owner);
			ca::tls::impl::ed25519_sign(seed, owner, content, twice);
			if (!ca::tls::impl::ed25519_verify(owner, content, twice))
				return 126;
			twice[length % 64U] = static_cast<ca::byte>(twice[length % 64U] ^ 4U);
			if (ca::tls::impl::ed25519_verify(owner, content, twice))
				return 127;
		}
		return padding > 50U ? 0 : 118;
	}

	/* The table's agreement on P-256, as agreements does X25519's. */
	auto p256_agreements(const ca::tls::crypto& c) noexcept -> int {
		ca::byte share[65];
		ca::byte other[65];
		ca::byte secret[32];
		ca::byte theirs[32];
		ca::byte scalar[32] = {};
		ca::byte peer[65];
		scalar[31] = 1U;
		ca::tls::impl::p256_share(scalar, peer);
		if (!c.agree(ca::tls::group::secp256r1, peer, share, secret) || share[0] != 4U || !same(share + 1U, secret, 32U))
			return 130;
		if (!c.agree(ca::tls::group::secp256r1, peer, other, theirs) || same(share, other, 65U))
			return 131;
		peer[64] = static_cast<ca::byte>(peer[64] ^ 1U);
		const auto nothing = c.agree(ca::tls::group::secp256r1, peer, share, secret);
		const auto shorter = c.agree(ca::tls::group::secp256r1, ca::span<const ca::byte>{peer, 64U}, share, secret);
		if (nothing || nothing.error() != ca::errc::invalid_argument || shorter)
			return 132;
		const auto offered = c.offer(ca::tls::group::secp256r1, share);
		if (!offered || !c.agree(ca::tls::group::secp256r1, share, other, theirs) || !c.complete(*offered, ca::tls::group::secp256r1, other, secret) || !same(secret, theirs, 32U))
			return 133;
		if (c.complete(*offered, ca::tls::group::secp256r1, peer, secret) || c.complete(*offered, ca::tls::group::x25519, ca::span<const ca::byte>{other, 32U}, secret))
			return 134;
		c.free_key(*offered);
		return 0;
	}

	/* Keys through the table: the one of RFC 6979 A.2.5 as PKCS #8 and as SEC 1, the one of
	   RFC 8032 7.1 as PKCS #8, as OpenSSL writes them. */
	auto keys(const ca::tls::crypto& c) noexcept -> int {
		using scheme = ca::tls::signature_scheme;
		ca::byte der[200];
		ca::byte point[65];
		ca::byte signature[100];
		const ca::span<const ca::byte> content{reinterpret_cast<const ca::byte*>("what is signed"), 14U};
		unhex("0460fed4ba255a9d31c961eb74c6356d68c049b8923b61fa6ce669622e60f29fb67903fe1008b8bc99a41ae9e95628bc64f2f1b20c2d7e9f5177a3c294d4462299", point);
		for (const char* const form : {
			"308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b0201010420c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721a1440342000460fed4ba255a9d31c961eb74c6356d68c049b8923b61fa6ce669622e60f29fb67903fe1008b8bc99a41ae9e95628bc64f2f1b20c2d7e9f5177a3c294d4462299",
			"30770201010420c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721a00a06082a8648ce3d030107a1440342000460fed4ba255a9d31c961eb74c6356d68c049b8923b61fa6ce669622e60f29fb67903fe1008b8bc99a41ae9e95628bc64f2f1b20c2d7e9f5177a3c294d4462299",
		}) {
			const ca::usz size = unhex(form, der);
			const auto key = c.load_key(ca::span<const ca::byte>{der, size});
			if (!key || key->_scheme != scheme::ecdsa_secp256r1_sha256)
				return 140;
			const auto made = c.sign(*key, content, signature);
			if (!made || *made > ca::tls::impl::ECDSA_P256_MAX || !ca::tls::impl::ecdsa_p256_verify(point, content, ca::span<const ca::byte>{signature, *made}))
				return 141;
			if (c.sign(*key, content, ca::span<ca::byte>{signature, 71U}))
				return 142;
			c.free_key(*key);
			for (ca::usz cut = 0U; cut < size; ++cut)
				if (c.load_key(ca::span<const ca::byte>{der, cut}))
					return 143;
			der[size] = 0U;
			if (c.load_key(ca::span<const ca::byte>{der, size + 1U}))
				return 144;
		}
		const ca::usz size = unhex("302e020100300506032b6570042204209d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", der);
		const auto key = c.load_key(ca::span<const ca::byte>{der, size});
		if (!key || key->_scheme != scheme::ed25519)
			return 145;
		const auto made = c.sign(*key, content, signature);
		unhex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", point);
		if (!made || *made != 64U || !ca::tls::impl::ed25519_verify(ca::span<const ca::byte>{point, 32U}, content, ca::span<const ca::byte>{signature, 64U}))
			return 146;
		if (c.sign(*key, content, ca::span<ca::byte>{signature, 63U}))
			return 147;
		c.free_key(*key);
		for (ca::usz cut = 0U; cut < size; ++cut)
			if (c.load_key(ca::span<const ca::byte>{der, cut}))
				return 148;
		return 0;
	}

	/* Every vector of a way to sign with RSA; the keys are taken once each. */
	template <typename K, ca::usz KN, typename V, ca::usz N>
	auto rsa_verified(const K (&keys)[KN], const V (&vectors)[N], const bool pss) noexcept -> int {
		static ca::tls::impl::rsa_public taken[KN];
		ca::byte modulus[ca::tls::impl::RSA_MAX];
		ca::byte exponent[8];
		ca::byte signature[tls_test::SHA512_LONGEST];
		for (ca::usz i = 0U; i < KN; ++i)
			if (!taken[i].begin(ca::span<const ca::byte>{modulus, unhex(keys[i].modulus, modulus)}, ca::span<const ca::byte>{exponent, unhex(keys[i].exponent, exponent)}))
				return 150;
		for (const V& v : vectors) {
			const ca::tls::impl::rsa_public& key = taken[v.key];
			const ca::span<const ca::byte> content{MESSAGE, unhex(v.message, MESSAGE)};
			const ca::span<const ca::byte> made{signature, unhex(v.signature, signature)};
			const bool is = pss ? key.verify_pss(content, made) : key.verify_pkcs1(static_cast<ca::tls::impl::rsa_hash>(v.hash), content, made);
			if (is != v.valid)
				return 151;
		}
		return 0;
	}

	static_assert(tls_test::RSA_PSS_LONGEST <= tls_test::SHA512_LONGEST && tls_test::RSA_PKCS1_LONGEST <= tls_test::SHA512_LONGEST);

	ca::byte DER[2400];

	/* The keys of tests/tls/rsa.hpp: what OpenSSL signed with each, then each through the table. */
	auto rsa_keys(const ca::tls::crypto& c) noexcept -> int {
		using hash = ca::tls::impl::rsa_hash;
		const ca::span<const ca::byte> content{reinterpret_cast<const ca::byte*>("content"), 7U};
		const ca::byte exponent[3] = {1U, 0U, 1U};
		for (const tls_test::rsa_key& k : tls_test::RSA_KEYS) {
			ca::byte modulus[ca::tls::impl::RSA_MAX];
			ca::byte signature[ca::tls::impl::RSA_MAX];
			ca::byte other[ca::tls::impl::RSA_MAX];
			const ca::usz size = unhex(k.modulus, modulus);
			ca::tls::impl::rsa_public key;
			if (!key.begin(ca::span<const ca::byte>{modulus, size}, exponent) || key.size() != size || size != (static_cast<ca::usz>(k.bits) + 7U) / 8U)
				return 160;
			unhex(k.pss, signature);
			if (!key.verify_pss(content, ca::span<const ca::byte>{signature, size}) || key.verify_pss(ca::span<const ca::byte>{content.data(), 6U}, ca::span<const ca::byte>{signature, size}))
				return 161;
			if (key.verify_pkcs1(hash::sha256, content, ca::span<const ca::byte>{signature, size}))
				return 162;
			const char* const made[3] = {k.sha256, k.sha384, k.sha512};
			for (ca::usz i = 0U; i < 3U; ++i) {
				unhex(made[i], signature);
				for (ca::usz j = 0U; j < 3U; ++j)
					if (key.verify_pkcs1(static_cast<hash>(j), content, ca::span<const ca::byte>{signature, size}) != (i == j))
						return 163;
				if (key.verify_pss(content, ca::span<const ca::byte>{signature, size}) || key.verify_pkcs1(static_cast<hash>(i), content, ca::span<const ca::byte>{signature, size - 1U}))
					return 164;
			}
			for (const char* const form : {k.pkcs8, k.pkcs1}) {
				if (ca::sv::str{form}.size() > 2U * sizeof(DER))
					return 165;
				const ca::usz length = unhex(form, DER);
				const auto loaded = c.load_key(ca::span<const ca::byte>{DER, length});
				if (!loaded || loaded->_scheme != ca::tls::signature_scheme::rsa_pss_rsae_sha256)
					return 166;
				const auto first = c.sign(*loaded, content, signature);
				const auto second = c.sign(*loaded, content, other);
				if (!first || !second || *first != size || *second != size || same(signature, other, size))
					return 167;
				if (!key.verify_pss(content, ca::span<const ca::byte>{signature, size}) || !key.verify_pss(content, ca::span<const ca::byte>{other, size}))
					return 168;
				signature[size / 2U] = static_cast<ca::byte>(signature[size / 2U] ^ 1U);
				if (key.verify_pss(content, ca::span<const ca::byte>{signature, size}) || c.sign(*loaded, content, ca::span<ca::byte>{signature, size - 1U}))
					return 169;
				c.free_key(*loaded);
				for (ca::usz cut = 0U; cut < length; cut += 5U)
					if (c.load_key(ca::span<const ca::byte>{DER, cut}))
						return 170;
				DER[length - 1U] = static_cast<ca::byte>(DER[length - 1U] ^ 2U);
				const auto unsound = c.load_key(ca::span<const ca::byte>{DER, length});
				if (unsound || unsound.error() != ca::errc::invalid_argument)
					return 171;
			}
		}
		return 0;
	}

	ca::byte CERTIFICATES[1U << 20U];

	/* The certificates of a PEM text, into chain; how many. */
	auto ders(ca::sv::str pem, ca::span<const ca::byte>* const chain, const ca::usz most, ca::usz& used) noexcept -> ca::usz {
		ca::usz count = 0U;
		for (auto block = ca::tls::impl::next_pem(pem); block && count < most; block = ca::tls::impl::next_pem(pem)) {
			const auto size = ca::tls::impl::decode_base64(block->_base64, ca::span<ca::byte>{CERTIFICATES + used, sizeof(CERTIFICATES) - used});
			if (!size)
				return 0U;
			chain[count++] = ca::span<const ca::byte>{CERTIFICATES + used, *size};
			used += *size;
		}
		return count;
	}

	/* limbo's chains. */
	auto chains(void) noexcept -> int {
		using chain = ca::borrowed_slice<const ca::span<const ca::byte>>;
		for (const tls_test::x509_vector& v : tls_test::X509_VECTORS) {
			ca::tls::impl::certificate_store store;
			ca::span<const ca::byte> sent[256];
			ca::usz used = 0U;
			if (v.sent > 256)
				return 180;
			for (int i = 0; i < v.sent + v.trusted; ++i) {
				const ca::sv::str hex{tls_test::X509_CERTIFICATES[tls_test::X509_PLACES[v.first + i]]};
				if (used + hex.size() / 2U > sizeof(CERTIFICATES))
					return 181;
				const ca::span<const ca::byte> der{CERTIFICATES + used, unhex(hex, CERTIFICATES + used)};
				used += der.size();
				if (i < v.sent)
					sent[i] = der;
				else
					(void)store.add(der);
			}
			ca::tls::impl::certificate leaf;
			const auto judged = store.judge(chain{sent, static_cast<ca::usz>(v.sent)}, v.name, v.at, leaf);
			store.end();
			if (static_cast<bool>(judged) != (v.valid != v.differs))
				return 182;
		}
		return 0;
	}

	auto addresses(void) noexcept -> int {
		ca::byte out[16];
		ca::byte expected[16];
		const auto is = [&out, &expected](const ca::sv::str text, const ca::sv::str hex) noexcept -> bool {
			return ca::tls::impl::read_address(text, out) == unhex(hex, expected) && same(out, expected, hex.size() / 2U);
		};
		if (!is("127.0.0.1", "7f000001") || !is("0.0.0.0", "00000000") || !is("255.255.255.255", "ffffffff") || !is("10.20.30.40", "0a141e28"))
			return 190;
		for (const ca::sv::str none : {ca::sv::str{""}, ca::sv::str{"1.2.3"}, ca::sv::str{"1.2.3.4.5"}, ca::sv::str{"256.1.1.1"}, ca::sv::str{"01.2.3.4"}, ca::sv::str{"1..2.3"}, ca::sv::str{"1.2.3."}, ca::sv::str{"a.b.c.d"}, ca::sv::str{"localhost"}, ca::sv::str{"1.2.3.4 "}})
			if (ca::tls::impl::read_address(none, out) != 0U)
				return 191;
		if (!is("::", "00000000000000000000000000000000") || !is("::1", "00000000000000000000000000000001") || !is("1::", "00010000000000000000000000000000"))
			return 192;
		if (!is("2001:db8::8a2e:370:7334", "20010db80000000000008a2e03707334") || !is("2001:DB8:0:0:0:8A2E:370:7334", "20010db80000000000008a2e03707334") || !is("1:2:3:4:5:6:7:8", "00010002000300040005000600070008") || !is("1:2:3:4:5:6:7::", "00010002000300040005000600070000"))
			return 193;
		for (const ca::sv::str none : {ca::sv::str{":"}, ca::sv::str{":::"}, ca::sv::str{"1:2:3:4:5:6:7"}, ca::sv::str{"1:2:3:4:5:6:7:8:9"}, ca::sv::str{"1::2::3"}, ca::sv::str{"12345::"}, ca::sv::str{"g::"}, ca::sv::str{"1:2:3:4:5:6:7:8::"}, ca::sv::str{"1:"}, ca::sv::str{":1"}, ca::sv::str{"::ffff:1.2.3.4"}})
			if (ca::tls::impl::read_address(none, out) != 0U)
				return 194;
		return 0;
	}

	/* The test authority's certificates, by the store and at times of one's choosing. */
	auto judgments(void) noexcept -> int {
		using chain = ca::borrowed_slice<const ca::span<const ca::byte>>;
		using alert = ca::tls::alert;
		constexpr ca::i64 in_2026 = 1790000000;
		constexpr ca::i64 in_2020 = 1590000000;
		constexpr ca::i64 in_2130 = 5050000000;
		ca::usz used = 0U;
		ca::span<const ca::byte> root[1];
		ca::span<const ca::byte> good[2];
		ca::span<const ca::byte> old[2];
		ca::span<const ca::byte> nameless[2];
		ca::span<const ca::byte> client[2];
		if (ders(tls_test::ROOT, root, 1U, used) != 1U || ders(tls_test::CHAIN, good, 2U, used) != 2U || ders(tls_test::OLD_CHAIN, old, 2U, used) != 2U)
			return 200;
		if (ders(tls_test::NAMELESS_CHAIN, nameless, 2U, used) != 2U || ders(tls_test::CLIENT_CHAIN, client, 2U, used) != 2U)
			return 201;
		ca::tls::impl::certificate_store store;
		ca::tls::impl::certificate leaf;
		const auto says = [&store, &leaf](const chain sent, const ca::sv::str name, const ca::i64 at) noexcept -> int {
			const auto judged = store.judge(sent, name, at, leaf);
			return judged ? 0 : static_cast<int>(judged.error());
		};
		if (says(good, "localhost", in_2026) != static_cast<int>(alert::unknown_ca) || !store.add(root[0]) || store.add(root[0].prefix(root[0].size() - 1U)) || store.add({}))
			return 202;
		if (says(good, "localhost", in_2026) != 0 || leaf._key_kind != ca::tls::impl::key_kind::p256 || !leaf.has_usable_key())
			return 203;
		for (const ca::sv::str name : {ca::sv::str{"LOCALHOST"}, ca::sv::str{"a.wild.test"}, ca::sv::str{"A.Wild.Test"}, ca::sv::str{"127.0.0.1"}})
			if (says(good, name, in_2026) != 0)
				return 204;
		for (const ca::sv::str name : {ca::sv::str{"localhos"}, ca::sv::str{"wild.test"}, ca::sv::str{"a.b.wild.test"}, ca::sv::str{".wild.test"}, ca::sv::str{"*.wild.test"}, ca::sv::str{"127.0.0.2"}, ca::sv::str{"::1"}, ca::sv::str{""}, ca::sv::str{"local host"}})
			if (says(good, name, in_2026) != static_cast<int>(alert::bad_certificate))
				return 205;
		if (says(good, "localhost", in_2020) != static_cast<int>(alert::certificate_expired) || says(good, "localhost", in_2130) != static_cast<int>(alert::certificate_expired))
			return 206;
		constexpr ca::i64 from = 1767225600;
		constexpr ca::i64 until = 4922899200;
		if (says(good, "localhost", from) != 0 || says(good, "localhost", from - 1) != static_cast<int>(alert::certificate_expired) || says(good, "localhost", until) != 0 || says(good, "localhost", until + 1) != static_cast<int>(alert::certificate_expired))
			return 214;
		if (says(old, "localhost", in_2026) != static_cast<int>(alert::certificate_expired) || says(old, "localhost", in_2020) != static_cast<int>(alert::certificate_expired))
			return 207;
		if (says(nameless, "localhost", in_2026) != static_cast<int>(alert::bad_certificate) || says(client, "localhost", in_2026) != static_cast<int>(alert::bad_certificate))
			return 208;
		if (says({}, "localhost", in_2026) != static_cast<int>(alert::bad_certificate) || says(chain{good, 1U}, "localhost", in_2026) != static_cast<int>(alert::unknown_ca))
			return 209;
		const ca::span<const ca::byte> swapped[2] = {good[0], good[0]};
		const ca::span<const ca::byte> more[4] = {good[0], client[0], old[1], good[1]};
		if (says(swapped, "localhost", in_2026) != static_cast<int>(alert::unknown_ca) || says(more, "localhost", in_2026) != 0)
			return 210;
		for (ca::usz at = 0U; at < good[0].size(); ++at) {
			static ca::byte changed[2048];
			ca::copy_bytes(changed, good[0].data(), good[0].size());
			changed[at] = static_cast<ca::byte>(changed[at] ^ 0x20U);
			const ca::span<const ca::byte> other[2] = {ca::span<const ca::byte>{changed, good[0].size()}, good[1]};
			if (says(other, "localhost", in_2026) == 0)
				return 211;
			const ca::span<const ca::byte> cut[2] = {good[0].prefix(at), good[1]};
			if (says(cut, "localhost", in_2026) != static_cast<int>(alert::bad_certificate))
				return 212;
		}
		store.end();
		if (says(good, "localhost", in_2026) != static_cast<int>(alert::unknown_ca) || !store.add(good[0]) || says(chain{good, 1U}, "localhost", in_2026) != 0 || says(chain{good, 1U}, "example.org", in_2026) == 0)
			return 213;
		store.end();
		return 0;
	}

	/* The certificates of a text in hexadecimal, a space between them, into list; how many. */
	auto unhexed(ca::sv::str text, ca::span<const ca::byte>* const list, const ca::usz most, ca::usz& used) noexcept -> ca::usz {
		ca::usz count = 0U;
		while (!text.empty() && count < most) {
			ca::usz size = 0U;
			while (size < text.size() && text[size] != ' ')
				++size;
			list[count++] = ca::span<const ca::byte>{CERTIFICATES + used, unhex(text.prefix(size), CERTIFICATES + used)};
			used += size / 2U;
			text  = text.without_prefix(size == text.size() ? size : size + 1U);
		}
		return count;
	}

	/* The chains made to be judged one way. */
	auto made_chains(void) noexcept -> int {
		using chain = ca::borrowed_slice<const ca::span<const ca::byte>>;
		constexpr ca::i64 in_2026 = 1790000000;
		for (const tls_test::made_chain& made : tls_test::MADE_CHAINS) {
			ca::tls::impl::certificate_store store;
			ca::tls::impl::certificate leaf;
			ca::span<const ca::byte> trusted[4];
			ca::span<const ca::byte> sent[8];
			ca::usz used = 0U;
			const ca::usz roots = unhexed(made.trusted, trusted, 4U, used);
			const ca::usz count = unhexed(made.sent, sent, 8U, used);
			for (ca::usz i = 0U; i < roots; ++i)
				if (!store.add(trusted[i]))
					return 240;
			const auto judged = store.judge(chain{sent, count}, made.name, in_2026, leaf);
			store.end();
			if ((judged ? 0 : static_cast<int>(judged.error())) != made.alert)
				return 241;
		}
		return 0;
	}

	/* The same through the table, at the time it is, and the keys it gives. */
	auto trusted(const ca::tls::crypto& c) noexcept -> int {
		using scheme = ca::tls::signature_scheme;
		ca::usz used = 0U;
		ca::span<const ca::byte> roots[3];
		ca::span<const ca::byte> good[2];
		ca::span<const ca::byte> wide[2];
		ca::span<const ca::byte> rsa[1];
		ca::span<const ca::byte> keys[3];
		if (ders(tls_test::ROOT, roots, 1U, used) != 1U || ders(tls_test::RSA_ROOT, roots + 1U, 1U, used) != 1U || ders(tls_test::OTHER_ROOT, roots + 2U, 1U, used) != 1U)
			return 220;
		if (ders(tls_test::CHAIN, good, 2U, used) != 2U || ders(tls_test::P384_CHAIN, wide, 2U, used) != 2U || ders(tls_test::RSA_CHAIN, rsa, 1U, used) != 1U)
			return 221;
		if (ders(tls_test::CHAIN_KEY, keys, 1U, used) != 1U || ders(tls_test::RSA_KEY, keys + 1U, 1U, used) != 1U)
			return 222;
		const auto store = c.new_roots(false);
		if (!store)
			return 223;
		const auto before = c.verify_chain(*store, good, "localhost");
		if (before || before.error() != ca::tls::alert::unknown_ca || !c.add_root(*store, roots[0]) || !c.add_root(*store, roots[1]) || c.add_root(*store, keys[0]))
			return 224;
		const auto first = c.verify_chain(*store, good, "localhost");
		const auto second = c.verify_chain(*store, wide, "localhost");
		const auto third = c.verify_chain(*store, rsa, "localhost");
		const auto stranger = c.verify_chain(*store, good, "example.org");
		if (!first || !second || !third || stranger || stranger.error() != ca::tls::alert::bad_certificate)
			return 225;
		const ca::span<const ca::byte> content{reinterpret_cast<const ca::byte*>("content"), 7U};
		ca::byte signature[512];
		const auto signer = c.load_key(keys[0]);
		const auto other = c.load_key(keys[1]);
		if (!signer || !other)
			return 226;
		const auto made = c.sign(*signer, content, signature);
		if (!made || !c.verify(*first, scheme::ecdsa_secp256r1_sha256, content, ca::span<const ca::byte>{signature, *made}))
			return 227;
		for (const scheme wrong : {scheme::ecdsa_secp384r1_sha384, scheme::rsa_pss_rsae_sha256, scheme::ed25519})
			if (c.verify(*first, wrong, content, ca::span<const ca::byte>{signature, *made}))
				return 228;
		if (c.verify(*second, scheme::ecdsa_secp256r1_sha256, content, ca::span<const ca::byte>{signature, *made}) || c.verify(*third, scheme::ecdsa_secp256r1_sha256, content, ca::span<const ca::byte>{signature, *made}))
			return 229;
		if (c.verify(*first, scheme::ecdsa_secp256r1_sha256, content.prefix(6U), ca::span<const ca::byte>{signature, *made}) || c.verify(signer->_handle, scheme::ecdsa_secp256r1_sha256, content, ca::span<const ca::byte>{signature, *made}))
			return 230;
		const ca::usz size = unhex(tls_test::P384_SIGNATURE, signature);
		if (!c.verify(*second, scheme::ecdsa_secp384r1_sha384, content, ca::span<const ca::byte>{signature, size}) || c.verify(*second, scheme::ecdsa_secp256r1_sha256, content, ca::span<const ca::byte>{signature, size}))
			return 231;
		const auto more = c.sign(*other, content, signature);
		if (!more || !c.verify(*third, scheme::rsa_pss_rsae_sha256, content, ca::span<const ca::byte>{signature, *more}) || c.verify(*third, scheme::rsa_pss_rsae_sha256, content.prefix(6U), ca::span<const ca::byte>{signature, *more}))
			return 232;
		c.free_key(*signer);
		c.free_key(*other);
		c.free_key(*first);
		c.free_key(*second);
		c.free_key(*third);
		c.free_roots(*store);
		const auto system = c.new_roots(true);
		if (!system)
			return 233;
		const auto unknown = c.verify_chain(*system, good, "localhost");
		if (unknown || unknown.error() != ca::tls::alert::unknown_ca)
			return 234;
		c.free_roots(*system);
		return 0;
	}

	/* What is well made and not ours, a key on P-384 and an RSA key too small, and what is not a
	   key. */
	auto absent(const ca::tls::crypto& c) noexcept -> int {
		ca::byte der[200];
		const ca::byte nothing[16] = {};
		const ca::usz other = unhex("3081b6020100301006072a8648ce3d020106052b8104002204819e30819b020101043000000000000000000000000000000000c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721a1640362000407c230d20b5acb84e2751245cfea6c662892bcf8486a018127aa5e16049a6fdd8ab5326d0f69b5b708eb595ab4ed6ef65577b0db3bcbd4a0a84306e0336ef65c3b79949f873b5b34d1b668feeb44143a25bfe079dc4bec36e82e87ae642419e9", der);
		const auto curve = c.load_key(ca::span<const ca::byte>{der, other});
		const ca::usz rsa = unhex("301d020100020300c001020103020101020101020101020101020101020101", der);
		const auto modulus = c.load_key(ca::span<const ca::byte>{der, rsa});
		const auto loaded = c.load_key(nothing);
		if (curve || curve.error() != ca::errc::not_supported || modulus || modulus.error() != ca::errc::not_supported)
			return 50;
		if (loaded || loaded.error() != ca::errc::invalid_argument)
			return 51;
		return 0;
	}

} // namespace

auto main(void) -> int {
	ca::tls::native native{};
	const ca::tls::crypto c = native.crypto();
	int failed = hashes(c);
	if (failed == 0)
		failed = sealed(c, ca::tls::cipher::chacha20_poly1305, tls_test::CHACHA20_POLY1305_VECTORS);
	if (failed == 0 && (failed = sealed(c, ca::tls::cipher::aes_128_gcm, tls_test::AES128_GCM_VECTORS)) != 0)
		failed += 100;
	if (failed == 0)
		failed = aes(false);
	if (failed == 0 && ca::tls::impl::has_aes_instructions() && (failed = aes(true)) != 0)
		failed += 20;
	if (failed == 0 && ca::tls::impl::has_aes_instructions())
		failed = aes_both();
	if (failed == 0)
		failed = products();
	if (failed == 0)
		failed = agreements(c);
	if (failed == 0 && (failed = wide_hashes(tls_test::SHA384_VECTORS, 48U)) != 0)
		failed += 4;
	if (failed == 0)
		failed = wide_hashes(tls_test::SHA512_VECTORS, 64U);
	if (failed == 0)
		failed = p256_products();
	if (failed == 0)
		failed = verified(tls_test::ECDSA_P256_VECTORS, ca::tls::impl::ecdsa_p256_verify);
	if (failed == 0 && (failed = verified(tls_test::ECDSA_P384_VECTORS, ca::tls::impl::ecdsa_p384_verify)) != 0)
		failed += 1;
	if (failed == 0 && (failed = verified(tls_test::ED25519_VECTORS, ca::tls::impl::ed25519_verify)) != 0)
		failed += 2;
	if (failed == 0)
		failed = signing();
	if (failed == 0)
		failed = rsa_verified(tls_test::RSA_PSS_KEYS, tls_test::RSA_PSS_VECTORS, true);
	if (failed == 0 && (failed = rsa_verified(tls_test::RSA_PKCS1_KEYS, tls_test::RSA_PKCS1_VECTORS, false)) != 0)
		failed += 2;
	if (failed == 0)
		failed = rsa_keys(c);
	if (failed == 0)
		failed = chains();
	if (failed == 0)
		failed = addresses();
	if (failed == 0)
		failed = judgments();
	if (failed == 0)
		failed = made_chains();
	if (failed == 0)
		failed = trusted(c);
	if (failed == 0)
		failed = p256_agreements(c);
	if (failed == 0)
		failed = keys(c);
	if (failed == 0)
		failed = absent(c);
	return failed;
}
