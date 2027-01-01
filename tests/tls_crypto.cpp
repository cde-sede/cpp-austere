// expect: exit 0
// The host's OpenSSL (tests/tls/openssl.hpp) behind ca::tls::crypto, then ca::tls::native (codes
// past 100), and what
// stands on them: SHA-256, HMAC (RFC 4231), the key schedule (the secrets of RFC 8448 3), both
// ciphers and their tampering, both key agreements (with the base point as the peer, the secret is
// one's own share), in one step or two, keys that are refused, PEM, a signature made by another
// program with a certified P-384 key. Then what one seals the other opens, they agree on both
// groups, and what one signs with the server's key, on P-256 and RSA's, the other verifies with its
// certificate. Then
// OpenSSL as the oracle of ca's own signatures: what it signs on P-256, ca verifies, on every size
// of content, and refuses once changed; what it signs with Ed25519, ca signs the same; what it
// signs with RSA keys of four sizes, ca verifies.
#include "5-collections/tls/credentials.hpp"
#include "5-collections/tls/impl/ecdsa.hpp"
#include "5-collections/tls/impl/ed25519.hpp"
#include "5-collections/tls/impl/rsa.hpp"
#include "5-collections/tls/native.hpp"
#include "5-collections/tls/roots.hpp"
#include "tls/authority.hpp"
#include "tls/client.hpp"
#include "tls/openssl.hpp"
#include "tls/rsa.hpp"

namespace {

	[[nodiscard]] auto is(const ca::tls::impl::secret& secret, const ca::sv::str hex) noexcept -> bool {
		const ca::span<const ca::byte> bytes{secret._bytes};
		if (hex.size() != bytes.size() * 2U)
			return false;
		for (ca::usz i = 0U; i < bytes.size(); ++i)
			if (hex[2U * i] != "0123456789abcdef"[bytes[i] >> 4U] || hex[2U * i + 1U] != "0123456789abcdef"[bytes[i] & 15U])
				return false;
		return true;
	}

	auto unhex(const ca::sv::str hex, ca::byte* const out) noexcept -> void {
		const auto digit = [](const char c) noexcept -> int { return c <= '9' ? c - '0' : c - 'a' + 10; };
		for (ca::usz i = 0U; i < hex.size() / 2U; ++i)
			out[i] = static_cast<ca::byte>(digit(hex[2U * i]) * 16 + digit(hex[2U * i + 1U]));
	}

	auto schedule(const ca::tls::crypto& c) noexcept -> int {
		const ca::tls::impl::secret none = ca::tls::impl::empty_hash(c);
		if (!is(none, "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855"))
			return 10;
		if (!is(ca::tls::impl::hmac(c, ca::sv::str{"Jefe"}, ca::sv::str{"what do ya want for nothing?"}), "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"))
			return 11;
		const ca::byte zeros[32] = {};
		const ca::tls::impl::secret early = ca::tls::impl::hmac(c, zeros, zeros);
		if (!is(early, "33ad0a1c607ec03b09e6cd9893680ce210adf300aa1f2660e1b22e10f170f92a"))
			return 12;
		const ca::tls::impl::secret salt = ca::tls::impl::derive_secret(c, early, "derived", none);
		if (!is(salt, "6f2615a108c702c5678f54fc9dbab69716c076189c48250cebeac3576c3611ba"))
			return 13;
		ca::byte shared[32];
		unhex("8bd4054fb55b9d63fdfbacf9f04b9f0d35e6d63f537563efd46272900f89492d", shared);
		if (!is(ca::tls::impl::hmac(c, salt._bytes, shared), "1dc826e93606aa6fdc0aadc12f741b01046aa6b99f691ed221a9f0ca043fbeac"))
			return 14;
		if (!ca::tls::impl::same_secret(none, none._bytes) || ca::tls::impl::same_secret(none, early._bytes) || ca::tls::impl::same_secret(none, ca::span<const ca::byte>{none._bytes, 31U}))
			return 15;
		return 0;
	}

	auto ciphers(const ca::tls::crypto& c, const ca::tls::cipher cipher) noexcept -> int {
		ca::tls::impl::secret secret{};
		ca::tls::impl::record_keys ours{};
		ca::tls::impl::record_keys theirs{};
		if (!ours.set(c, cipher, secret) || !theirs.set(c, cipher, secret))
			return 20;
		for (int i = 0; i < 4; ++i) {
			ca::byte text[5] = {'h', 'e', 'l', 'l', 'o'};
			ca::byte tag[16];
			const ca::byte header[5] = {23U, 3U, 3U, 0U, 21U};
			if (!ours.seal(c, header, text, tag) || text[0] == 'h')
				return 21;
			ca::byte damaged[5];
			ca::copy_bytes(damaged, text, 5U);
			damaged[i] = static_cast<ca::byte>(damaged[i] ^ 1U);
			if (theirs.open(c, header, damaged, tag))
				return 22;
			ca::copy_bytes(damaged, text, 5U);
			if (theirs.open(c, text, damaged, tag))
				return 23;
			if (!theirs.open(c, header, text, tag) || text[4] != 'o' || theirs.count() != ours.count())
				return 24;
			if (i == 2 && (!ours.update(c) || !theirs.update(c) || ours.count() != 0U))
				return 25;
		}
		ours.wipe(c);
		theirs.wipe(c);
		return 0;
	}

	auto agreements(const ca::tls::crypto& c) noexcept -> int {
		ca::byte share[65];
		ca::byte secret[32];
		ca::byte peer[65] = {9U};
		if (!c.agree(ca::tls::group::x25519, ca::span<const ca::byte>{peer, 32U}, ca::span<ca::byte>{share, 32U}, secret))
			return 30;
		for (int i = 0; i < 32; ++i)
			if (share[i] != secret[i])
				return 31;
		peer[0] = 0U;
		if (c.agree(ca::tls::group::x25519, ca::span<const ca::byte>{peer, 32U}, ca::span<ca::byte>{share, 32U}, secret))
			return 32;
		unhex("046b17d1f2e12c4247f8bce6e563a440f277037d812deb33a0f4a13945d898c2964fe342e2fe1a7f9b8ee7eb4a7c0f9e162bce33576b315ececbb6406837bf51f5", peer);
		if (!c.agree(ca::tls::group::secp256r1, peer, share, secret))
			return 33;
		for (int i = 0; i < 32; ++i)
			if (share[1 + i] != secret[i])
				return 34;
		peer[64] = 0U;
		if (c.agree(ca::tls::group::secp256r1, peer, share, secret))
			return 35;
		for (const ca::tls::group group : {ca::tls::group::x25519, ca::tls::group::secp256r1}) {
			const ca::usz size = group == ca::tls::group::x25519 ? 32U : 65U;
			ca::byte answer[65];
			ca::byte theirs[32];
			const auto offered = c.offer(group, ca::span<ca::byte>{share, size});
			if (!offered || !c.agree(group, ca::span<const ca::byte>{share, size}, ca::span<ca::byte>{answer, size}, theirs) || !c.complete(*offered, group, ca::span<const ca::byte>{answer, size}, secret))
				return 36;
			c.free_key(*offered);
			for (int i = 0; i < 32; ++i)
				if (secret[i] != theirs[i])
					return 37;
		}
		return 0;
	}

	auto keys(const ca::tls::crypto& c) noexcept -> int {
		using credentials = ca::tls::credentials<>;
		auto made = credentials::make(c, tls_test::CERTIFICATE, tls_test::KEY);
		if (!made || !made->identity().holds() || made->identity().key()._scheme != ca::tls::signature_scheme::ecdsa_secp256r1_sha256)
			return 40;
		const ca::span<const ca::byte> message = made->identity().certificates();
		if (message[0U] != 11U || message.size() != 4U + (static_cast<ca::usz>(message[2U]) << 8U | message[3U]) || message[11U - 3U] != 0U)
			return 41;
		auto moved = ca::move(*made);
		if (!made->cleanup() || !moved.cleanup() || !moved.cleanup())
			return 42;
		const auto refused = [&c](const ca::sv::str chain, const ca::sv::str key) noexcept -> bool {
			const auto tried = credentials::make(c, chain, key);
			return !tried && tried.error() == ca::errc::invalid_argument;
		};
		if (!refused("", tls_test::KEY) || !refused(tls_test::CERTIFICATE, "") || !refused(tls_test::KEY, tls_test::KEY) || !refused(tls_test::CERTIFICATE, tls_test::CERTIFICATE))
			return 43;
		if (!refused(tls_test::CERTIFICATE, "-----BEGIN PRIVATE KEY-----\nAAAA\n-----END PRIVATE KEY-----\n") || !refused("-----BEGIN CERTIFICATE-----\nA*==\n-----END CERTIFICATE-----", tls_test::KEY))
			return 44;
		ca::byte out[8];
		const auto decoded = ca::tls::impl::decode_base64("aGk\n=", out);
		if (!decoded || *decoded != 2U || out[0] != 'h' || out[1] != 'i')
			return 45;
		if (ca::tls::impl::decode_base64("aGk", out) || ca::tls::impl::decode_base64("a=Gk", out) || ca::tls::impl::decode_base64("====", out) || ca::tls::impl::decode_base64("aGVsbG8gd29ybGQh", out))
			return 46;
		return 0;
	}

	auto signatures(const ca::tls::crypto& c) noexcept -> int {
		auto roots = ca::tls::roots<>::make(c, tls_test::ROOT);
		auto certified = ca::tls::credentials<>::make(c, tls_test::P384_CHAIN, tls_test::CHAIN_KEY);
		if (!roots || !certified)
			return 50;
		ca::tls::impl::byte_reader list{certified->identity().certificates().without_prefix(8U)};
		ca::span<const ca::byte> chain[2];
		for (ca::span<const ca::byte>& one : chain) {
			one = list.vector(3U);
			(void)list.vector(2U);
		}
		void* const store = roots->trust().roots();
		const auto key = c.verify_chain(store, chain, "localhost");
		if (!key || c.verify_chain(store, chain, "") || c.verify_chain(store, {}, "localhost") || c.verify_chain(store, ca::borrowed_slice<const ca::span<const ca::byte>>{chain, 1U}, "localhost"))
			return 51;
		ca::byte signature[(sizeof(tls_test::P384_SIGNATURE) - 1U) / 2U];
		unhex(tls_test::P384_SIGNATURE, signature);
		using scheme = ca::tls::signature_scheme;
		const ca::sv::str content = "content";
		if (!c.verify(*key, scheme::ecdsa_secp384r1_sha384, content, signature) || c.verify(*key, scheme::ecdsa_secp384r1_sha384, ca::sv::str{"contents"}, signature))
			return 52;
		if (c.verify(*key, scheme::ecdsa_secp256r1_sha256, content, signature) || c.verify(*key, scheme::rsa_pss_rsae_sha256, content, signature) || c.verify(*key, scheme::ed25519, content, signature) || c.verify(*key, scheme::ecdsa_secp384r1_sha384, content, {}))
			return 53;
		ca::byte unlisted[(sizeof(tls_test::P384_SHA256_SIGNATURE) - 1U) / 2U];
		unhex(tls_test::P384_SHA256_SIGNATURE, unlisted);
		if (c.verify(*key, scheme::ecdsa_secp256r1_sha256, content, unlisted))
			return 55;
		c.free_key(*key);
		return certified->cleanup() && roots->cleanup() ? 0 : 54;
	}

	auto all(const ca::tls::crypto& c) noexcept -> int {
		int failed = schedule(c);
		if (failed == 0)
			failed = ciphers(c, ca::tls::cipher::aes_128_gcm);
		if (failed == 0)
			failed = ciphers(c, ca::tls::cipher::chacha20_poly1305);
		if (failed == 0)
			failed = agreements(c);
		if (failed == 0)
			failed = keys(c);
		if (failed == 0)
			failed = signatures(c);
		return failed;
	}

	/* What one of them seals, the other opens: both ciphers, each way. */
	auto across(const ca::tls::crypto& one, const ca::tls::crypto& other) noexcept -> int {
		for (const ca::tls::cipher cipher : {ca::tls::cipher::aes_128_gcm, ca::tls::cipher::chacha20_poly1305}) {
			ca::tls::impl::secret secret{};
			secret._bytes[0] = 7U;
			ca::tls::impl::record_keys ours{};
			ca::tls::impl::record_keys theirs{};
			if (!ours.set(one, cipher, secret) || !theirs.set(other, cipher, secret))
				return 60;
			ca::byte text[2000];
			for (ca::usz size = 0U; size <= sizeof(text); size += 37U) {
				ca::fill_bytes(text, 0x5aU, size);
				ca::byte tag[16];
				const ca::byte header[5] = {23U, 3U, 3U, static_cast<ca::byte>((size + 16U) >> 8U), static_cast<ca::byte>(size + 16U)};
				if (!ours.seal(one, header, ca::span<ca::byte>{text, size}, tag) || !theirs.open(other, header, ca::span<ca::byte>{text, size}, tag))
					return 61;
				for (ca::usz i = 0U; i < size; ++i)
					if (text[i] != 0x5aU)
						return 62;
			}
			ours.wipe(one);
			theirs.wipe(other);
		}
		ca::byte share[32];
		ca::byte answer[32];
		ca::byte secret[32];
		ca::byte theirs[32];
		const auto offered = one.offer(ca::tls::group::x25519, share);
		if (!offered || !other.agree(ca::tls::group::x25519, share, answer, theirs) || !one.complete(*offered, ca::tls::group::x25519, answer, secret))
			return 63;
		one.free_key(*offered);
		for (int i = 0; i < 32; ++i)
			if (secret[i] != theirs[i])
				return 64;
		ca::byte point[65];
		ca::byte reply[65];
		const auto curve = one.offer(ca::tls::group::secp256r1, point);
		if (!curve || !other.agree(ca::tls::group::secp256r1, point, reply, theirs) || !one.complete(*curve, ca::tls::group::secp256r1, reply, secret))
			return 65;
		one.free_key(*curve);
		for (int i = 0; i < 32; ++i)
			if (secret[i] != theirs[i])
				return 66;
		return 0;
	}

	/* What one signs with the server's key, the other verifies with the key of its certificate. */
	auto signed_across(const ca::tls::crypto& one, const ca::tls::crypto& other, const bool rsa) noexcept -> int {
		using scheme = ca::tls::signature_scheme;
		auto roots = ca::tls::roots<>::make(other, rsa ? ca::sv::str{tls_test::RSA_ROOT} : ca::sv::str{tls_test::ROOT});
		auto certified = ca::tls::credentials<>::make(one, rsa ? ca::sv::str{tls_test::RSA_CHAIN} : ca::sv::str{tls_test::CHAIN}, rsa ? ca::sv::str{tls_test::RSA_KEY} : ca::sv::str{tls_test::CHAIN_KEY});
		const scheme how = rsa ? scheme::rsa_pss_rsae_sha256 : scheme::ecdsa_secp256r1_sha256;
		if (!roots || !certified || certified->identity().key()._scheme != how)
			return 70;
		ca::tls::impl::byte_reader list{certified->identity().certificates().without_prefix(8U)};
		ca::span<const ca::byte> chain[2];
		const ca::usz count = rsa ? 1U : 2U;
		for (ca::usz i = 0U; i < count; ++i) {
			chain[i] = list.vector(3U);
			(void)list.vector(2U);
		}
		const auto key = other.verify_chain(roots->trust().roots(), ca::borrowed_slice<const ca::span<const ca::byte>>{chain, count}, "localhost");
		if (!key)
			return 71;
		ca::byte content[300];
		for (ca::usz size = 0U; size <= sizeof(content); size += rsa ? 23U : 7U) {
			ca::fill_bytes(content, static_cast<ca::byte>(size), size);
			ca::byte signature[512];
			const auto made = one.sign(certified->identity().key(), ca::span<const ca::byte>{content, size}, signature);
			if (!made || !other.verify(*key, how, ca::span<const ca::byte>{content, size}, ca::span<const ca::byte>{signature, *made}))
				return 72;
			if (other.verify(*key, how, ca::span<const ca::byte>{content, size + 1U}, ca::span<const ca::byte>{signature, *made}))
				return 73;
		}
		other.free_key(*key);
		return certified->cleanup() && roots->cleanup() ? 0 : 74;
	}

	/* The keys of RFC 6979 A.2.5 and RFC 8032 7.1, as PKCS #8, loaded by both. */
	auto oracle(const ca::tls::crypto& openssl, const ca::tls::crypto& native) noexcept -> int {
		ca::byte der[160];
		ca::byte point[65];
		unhex("308187020100301306072a8648ce3d020106082a8648ce3d030107046d306b0201010420c9afa9d845ba75166b5c215767b1d6934e50c3db36e89b127b8a622b120f6721a1440342000460fed4ba255a9d31c961eb74c6356d68c049b8923b61fa6ce669622e60f29fb67903fe1008b8bc99a41ae9e95628bc64f2f1b20c2d7e9f5177a3c294d4462299", der);
		unhex("0460fed4ba255a9d31c961eb74c6356d68c049b8923b61fa6ce669622e60f29fb67903fe1008b8bc99a41ae9e95628bc64f2f1b20c2d7e9f5177a3c294d4462299", point);
		const auto theirs = openssl.load_key(ca::span<const ca::byte>{der, 138U});
		unhex("302e020100300506032b6570042204209d61b19deffd5a60ba844af492ec2cc44449c5697b326919703bac031cae7f60", der);
		const auto edwards = openssl.load_key(ca::span<const ca::byte>{der, 48U});
		const auto ours = native.load_key(ca::span<const ca::byte>{der, 48U});
		if (!theirs || !edwards || !ours || theirs->_scheme != ca::tls::signature_scheme::ecdsa_secp256r1_sha256 || edwards->_scheme != ours->_scheme)
			return 80;
		ca::byte owner[32];
		unhex("d75a980182b10ab7d54bfed3c964073a0ee172f3daa62325af021a68f707511a", owner);
		ca::byte content[300];
		for (ca::usz size = 0U; size <= sizeof(content); ++size) {
			ca::fill_bytes(content, static_cast<ca::byte>(size * 3U), size);
			const ca::span<const ca::byte> whole{content, size};
			ca::byte signature[128];
			const auto made = openssl.sign(*theirs, whole, signature);
			if (!made || !ca::tls::impl::ecdsa_p256_verify(point, whole, ca::span<const ca::byte>{signature, *made}))
				return 81;
			signature[*made - 1U - size % 40U] = static_cast<ca::byte>(signature[*made - 1U - size % 40U] ^ 1U);
			if (ca::tls::impl::ecdsa_p256_verify(point, whole, ca::span<const ca::byte>{signature, *made}))
				return 82;
			ca::byte same[64];
			const auto one = openssl.sign(*edwards, whole, signature);
			const auto other = native.sign(*ours, whole, same);
			if (!one || !other || *one != 64U || *other != 64U || !ca::tls::impl::ed25519_verify(owner, whole, ca::span<const ca::byte>{signature, 64U}))
				return 83;
			for (int i = 0; i < 64; ++i)
				if (signature[i] != same[i])
					return 84;
		}
		openssl.free_key(*theirs);
		openssl.free_key(*edwards);
		native.free_key(*ours);
		static ca::byte whole[2400];
		for (const tls_test::rsa_key& k : tls_test::RSA_KEYS) {
			const ca::sv::str form{k.pkcs8};
			const ca::sv::str number{k.modulus};
			ca::byte modulus[512];
			const ca::byte exponent[3] = {1U, 0U, 1U};
			unhex(form, whole);
			unhex(number, modulus);
			ca::tls::impl::rsa_public half;
			const auto key = openssl.load_key(ca::span<const ca::byte>{whole, form.size() / 2U});
			if (!key || !half.begin(ca::span<const ca::byte>{modulus, number.size() / 2U}, exponent))
				return 85;
			for (ca::usz size = 0U; size <= sizeof(content); size += 29U) {
				const ca::span<const ca::byte> part{content, size};
				ca::byte signature[512];
				const auto made = openssl.sign(*key, part, signature);
				if (!made || !half.verify_pss(part, ca::span<const ca::byte>{signature, *made}))
					return 86;
				signature[size % *made] = static_cast<ca::byte>(signature[size % *made] ^ 8U);
				if (half.verify_pss(part, ca::span<const ca::byte>{signature, *made}))
					return 87;
			}
			openssl.free_key(*key);
		}
		return 0;
	}

} // namespace

auto main(void) -> int {
	auto openssl = tls_test::openssl::make();
	if (!openssl)
		return openssl.error().cleanup() ? 1 : 2;
	ca::tls::native native;
	int failed = all(openssl->crypto());
	if (failed == 0 && (failed = all(native.crypto())) != 0)
		failed += 100;
	if (failed == 0)
		failed = across(native.crypto(), openssl->crypto());
	if (failed == 0)
		failed = across(openssl->crypto(), native.crypto());
	if (failed == 0)
		failed = signed_across(native.crypto(), openssl->crypto(), false);
	if (failed == 0)
		failed = signed_across(openssl->crypto(), native.crypto(), false);
	if (failed == 0 && (failed = signed_across(native.crypto(), openssl->crypto(), true)) != 0)
		failed += 5;
	if (failed == 0 && (failed = signed_across(openssl->crypto(), native.crypto(), true)) != 0)
		failed += 5;
	if (failed == 0)
		failed = oracle(openssl->crypto(), native.crypto());
	return openssl->cleanup() ? failed : 3;
}
