#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/launder.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/environment/getenv.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/fstat.hpp"
#include "3-system/file/open.hpp"
#include "3-system/file/read.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/random/getentropy.hpp"
#include "3-system/time/clock.hpp"
#include "3-system/time/now.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "5-collections/tls/alert.hpp"
#include "5-collections/tls/cipher.hpp"
#include "5-collections/tls/crypto_state.hpp"
#include "5-collections/tls/crypto_table.hpp"
#include "5-collections/tls/group.hpp"
#include "5-collections/tls/impl/aes128_gcm.hpp"
#include "5-collections/tls/impl/aes_instructions.hpp"
#include "5-collections/tls/impl/certificate.hpp"
#include "5-collections/tls/impl/certificate_store.hpp"
#include "5-collections/tls/impl/chacha20.hpp"
#include "5-collections/tls/impl/der_reader.hpp"
#include "5-collections/tls/impl/disclosed.hpp"
#include "5-collections/tls/impl/ecdsa.hpp"
#include "5-collections/tls/impl/ed25519.hpp"
#include "5-collections/tls/impl/p256.hpp"
#include "5-collections/tls/impl/pem.hpp"
#include "5-collections/tls/impl/poly1305.hpp"
#include "5-collections/tls/impl/rsa.hpp"
#include "5-collections/tls/impl/sha256.hpp"
#include "5-collections/tls/impl/x25519.hpp"
#include "5-collections/tls/native.hpp"
#include "5-collections/tls/private_key.hpp"
#include "5-collections/tls/signature_scheme.hpp"


namespace {

	constexpr ca::usz KEY = 32U;
	constexpr ca::usz TAG = 16U;

	static_assert(sizeof(ca::tls::impl::sha256) <= sizeof(ca::tls::sha256_state) && alignof(ca::tls::impl::sha256) <= alignof(ca::tls::sha256_state));

	/* An aead_state holds an aes128_gcm, or the 32 bytes of a ChaCha20 key, and in its last byte
	   which. */
	constexpr ca::usz KIND = sizeof(ca::tls::aead_state) - 1U;
	constexpr ca::byte CHACHA20 = 0U;
	constexpr ca::byte AES = 1U;

	static_assert(sizeof(ca::tls::impl::aes128_gcm) <= KIND && alignof(ca::tls::impl::aes128_gcm) <= alignof(ca::tls::aead_state));

	/* A key of ours: a scalar of a key exchange or a signing key, and for Ed25519 its public half.
	   Its address goes out with a bit set that tells it from a key of the rest. */
	struct held final {
			using self = held;

			ca::byte _kind;
			ca::byte _secret[KEY];
			ca::byte _public[KEY];
	}; // struct held

	/* The key of a certificate that was found good: a point or 32 bytes, or an RSA key. */
	struct held_public final {
			using self = held_public;

			ca::byte _kind;
			ca::tls::impl::key_kind _key;
			ca::usz _size;
			ca::byte _bytes[97];
			ca::tls::impl::rsa_public _rsa;
	}; // struct held_public

	/* An RSA key of ours: what its address points to begins as a held does, with its kind. */
	struct held_rsa final {
			using self = held_rsa;

			ca::byte _kind;
			ca::tls::impl::rsa_private _key;
	}; // struct held_rsa

	constexpr ca::usz OURS_BIT = 1U;
	constexpr ca::usz POINT = 65U;
	constexpr ca::byte OF_X25519 = 0U;
	constexpr ca::byte OF_P256 = 1U;
	constexpr ca::byte OF_ED25519 = 2U;
	constexpr ca::byte OF_RSA = 3U;
	constexpr ca::byte OF_PUBLIC = 4U;

	[[nodiscard]] auto rest_of(void* const provider) noexcept -> const ca::tls::crypto& {
		return *static_cast<const ca::tls::crypto*>(provider);
	}

	[[nodiscard]] auto hash_of(ca::tls::sha256_state& state) noexcept -> ca::tls::impl::sha256& {
		return *ca::launder(reinterpret_cast<ca::tls::impl::sha256*>(state._bytes));
	}

	[[nodiscard]] auto aes_of(ca::tls::aead_state& state) noexcept -> ca::tls::impl::aes128_gcm& {
		return *ca::launder(reinterpret_cast<ca::tls::impl::aes128_gcm*>(state._bytes));
	}

	[[nodiscard]] auto is_ours(const void* const key) noexcept -> bool {
		return (reinterpret_cast<ca::usz>(key) & OURS_BIT) != 0U;
	}

	[[nodiscard]] auto held_of(void* const key) noexcept -> held& {
		return *reinterpret_cast<held*>(reinterpret_cast<ca::usz>(key) & ~OURS_BIT);
	}

	[[nodiscard]] auto handle_of(held* const key) noexcept -> void* {
		return reinterpret_cast<void*>(reinterpret_cast<ca::usz>(key) | OURS_BIT);
	}

	[[nodiscard]] auto new_held(const ca::byte kind) noexcept -> ca::result<held*> {

		const auto block = ca::heap{}.allocate(sizeof(held), alignof(ca::u64));
		if (!block) [[unlikely]]
			return block.propagate();
		held* const key = static_cast<held*>(block->data());
		ca::wipe_bytes(key, sizeof(held));
		key->_kind = kind;
		return key;
	}

	auto free_held(held* const key) noexcept -> void {

		const ca::usz size = key->_kind == OF_RSA ? sizeof(held_rsa) : (key->_kind == OF_PUBLIC ? sizeof(held_public) : sizeof(held));
		ca::wipe_bytes(key, size);
		ca::heap{}.deallocate(ca::allocation{key, size}, alignof(ca::u64));
	}

	/* A scalar of group drawn at random; on P-256 one in 2^32 draws is the order or more, and
	   another is drawn. */
	[[nodiscard]] auto draw(const ca::tls::group group, const ca::span<ca::byte> scalar) noexcept -> ca::result<void> {
		for (;;) {
			const auto drawn = ca::sys::getentropy(scalar);
			if (!drawn) [[unlikely]]
				return drawn.propagate();
			if (group == ca::tls::group::x25519 || ca::tls::impl::p256_is_scalar(scalar))
				return ca::result<void>{};
		}
	}

	auto share_of(const ca::tls::group group, const ca::span<const ca::byte> scalar, const ca::span<ca::byte> share) noexcept -> void {

		if (group == ca::tls::group::x25519)
			ca::tls::impl::x25519_share(scalar, share);
		else
			ca::tls::impl::p256_share(scalar, share);
	}

	[[nodiscard]] auto shared(const ca::tls::group group, const ca::span<const ca::byte> scalar, const ca::span<const ca::byte> peer, const ca::span<ca::byte> secret) noexcept -> bool {

		if (group == ca::tls::group::x25519)
			return peer.size() == KEY && ca::tls::impl::x25519(scalar, peer, secret);
		return peer.size() == POINT && ca::tls::impl::p256_agree(scalar, peer, secret);
	}

	[[nodiscard]] auto is_native(const ca::tls::group group) noexcept -> bool {
		return group == ca::tls::group::x25519 || group == ca::tls::group::secp256r1;
	}


	// -- HASH ---------------------------------------------------------------

	auto sha256_begin(void*, ca::tls::sha256_state& state) noexcept -> void {
		hash_of(state).begin();
	}

	auto sha256_add(void*, ca::tls::sha256_state& state, const ca::span<const ca::byte> bytes) noexcept -> void {
		hash_of(state).add(bytes);
	}

	auto sha256_end(void*, ca::tls::sha256_state& state, const ca::span<ca::byte> digest) noexcept -> void {
		hash_of(state).end(digest);
	}


	// -- CIPHER -------------------------------------------------------------

	[[nodiscard]] auto aead_begin(void*, ca::tls::aead_state& state, const ca::tls::cipher cipher, const ca::span<const ca::byte> key) noexcept -> ca::result<void> {

		if (cipher == ca::tls::cipher::chacha20_poly1305) {
			for (ca::usz i = 0U; i < KEY; ++i)
				state._bytes[i] = key[i];
			state._bytes[KIND] = CHACHA20;
		}
		else {
			aes_of(state).begin(key, ca::tls::impl::has_aes_instructions());
			state._bytes[KIND] = AES;
		}
		return ca::result<void>{};
	}

	auto aead_end(void*, ca::tls::aead_state& state) noexcept -> void {
		ca::wipe_bytes(state._bytes, sizeof(state._bytes));
	}

	/* The tag of header and text, already encrypted (RFC 8439 2.8). */
	auto authenticate(const ca::span<const ca::byte> key, const ca::span<const ca::byte> nonce, const ca::span<const ca::byte> header, const ca::span<const ca::byte> text, const ca::span<ca::byte> tag) noexcept -> void {

		ca::byte once[KEY];
		ca::tls::impl::chacha20_mac_key(key, nonce, once);
		ca::tls::impl::poly1305 mac;
		mac.begin(once);
		mac.add(header);
		mac.pad();
		mac.add(text);
		mac.pad();
		ca::byte sizes[16];
		for (ca::usz i = 0U; i < 8U; ++i) {
			     sizes[i] = static_cast<ca::byte>(static_cast<ca::u64>(header.size()) >> (8U * i));
			sizes[8U + i] = static_cast<ca::byte>(static_cast<ca::u64>(text.size()) >> (8U * i));
		}
		mac.add(sizes);
		mac.end(tag);
		ca::wipe_bytes(once, sizeof(once));
	}

	[[nodiscard]] auto seal(void*, ca::tls::aead_state& state, const ca::span<const ca::byte> nonce, const ca::span<const ca::byte> header, const ca::span<ca::byte> text, const ca::span<ca::byte> tag) noexcept -> ca::result<void> {

		if (state._bytes[KIND] == AES) {
			aes_of(state).seal(nonce, header, text, tag);
			return ca::result<void>{};
		}
		const ca::span<const ca::byte> key{state._bytes, KEY};
		ca::tls::impl::chacha20(key, nonce, 1U, text);
		authenticate(key, nonce, header, text, tag);
		return ca::result<void>{};
	}

	[[nodiscard]] auto open(void*, ca::tls::aead_state& state, const ca::span<const ca::byte> nonce, const ca::span<const ca::byte> header, const ca::span<ca::byte> text, const ca::span<const ca::byte> tag) noexcept -> ca::result<void> {

		if (state._bytes[KIND] == AES) {
			if (!aes_of(state).open(nonce, header, text, tag))
				return ca::failure{ca::errc::invalid_argument};
			return ca::result<void>{};
		}
		const ca::span<const ca::byte> key{state._bytes, KEY};
		ca::byte expected[TAG];
		authenticate(key, nonce, header, text, expected);
		ca::byte different = 0U;
		for (ca::usz i = 0U; i < TAG; ++i)
			different |= static_cast<ca::byte>(expected[i] ^ tag[i]);
		if (ca::tls::impl::disclosed(different) != 0U)
			return ca::failure{ca::errc::invalid_argument};
		ca::tls::impl::chacha20(key, nonce, 1U, text);
		return ca::result<void>{};
	}


	// -- KEY EXCHANGE -------------------------------------------------------

	[[nodiscard]] auto agree(void* const provider, const ca::tls::group group, const ca::span<const ca::byte> peer, const ca::span<ca::byte> share, const ca::span<ca::byte> secret) noexcept -> ca::result<void> {

		if (!is_native(group)) {
			if (!rest_of(provider).holds())
				return ca::failure{ca::errc::not_supported};
			return rest_of(provider).agree(group, peer, share, secret);
		}
		ca::byte scalar[KEY];
		const auto drawn = draw(group, scalar);
		if (!drawn) [[unlikely]]
			return drawn.propagate();
		share_of(group, scalar, share);
		const bool done = shared(group, scalar, peer, secret);
		ca::wipe_bytes(scalar, sizeof(scalar));
		if (!done)
			return ca::failure{ca::errc::invalid_argument};
		return ca::result<void>{};
	}

	[[nodiscard]] auto offer(void* const provider, const ca::tls::group group, const ca::span<ca::byte> share) noexcept -> ca::result<void*> {

		if (!is_native(group)) {
			if (!rest_of(provider).holds())
				return ca::failure{ca::errc::not_supported};
			return rest_of(provider).offer(group, share);
		}
		const auto key = new_held(group == ca::tls::group::x25519 ? OF_X25519 : OF_P256);
		if (!key) [[unlikely]]
			return key.propagate();
		const auto drawn = draw(group, (*key)->_secret);
		if (!drawn) [[unlikely]] {
			free_held(*key);
			return drawn.propagate();
		}
		share_of(group, (*key)->_secret, share);
		return handle_of(*key);
	}

	[[nodiscard]] auto complete(void* const provider, void* const offered, const ca::tls::group group, const ca::span<const ca::byte> peer, const ca::span<ca::byte> secret) noexcept -> ca::result<void> {

		if (!is_ours(offered))
			return rest_of(provider).complete(offered, group, peer, secret);
		const held& key = held_of(offered);
		if (key._kind != (group == ca::tls::group::x25519 ? OF_X25519 : OF_P256) || !shared(group, key._secret, peer, secret))
			return ca::failure{ca::errc::invalid_argument};
		return ca::result<void>{};
	}

	auto free_key(void* const provider, void* const key) noexcept -> void {

		if (is_ours(key))
			free_held(&held_of(key));
		else if (rest_of(provider).holds())
			rest_of(provider).free_key(key);
	}


	// -- SIGNING KEYS -------------------------------------------------------

	constexpr ca::byte EC_KEY[] = {0x2aU, 0x86U, 0x48U, 0xceU, 0x3dU, 0x02U, 0x01U};
	constexpr ca::byte PRIME256V1[] = {0x2aU, 0x86U, 0x48U, 0xceU, 0x3dU, 0x03U, 0x01U, 0x07U};
	constexpr ca::byte ED25519[] = {0x2bU, 0x65U, 0x70U};
	constexpr ca::byte RSA[] = {0x2aU, 0x86U, 0x48U, 0x86U, 0xf7U, 0x0dU, 0x01U, 0x01U, 0x01U};
	constexpr ca::byte DER_NULL = 0x05U;
	constexpr ca::usz RSA_MIN = 256U;
	constexpr ca::byte DER_FIRST = 0xa0U;

	enum class parsed : ca::byte {
		ours,
		rsa,
		other,
		wrong,
	};

	template <ca::usz N>
	[[nodiscard]] auto is(const ca::span<const ca::byte> name, const ca::byte (&expected)[N]) noexcept -> bool {

		if (name.size() != N)
			return false;
		for (ca::usz i = 0U; i < N; ++i)
			if (name[i] != expected[i])
				return false;
		return true;
	}

	/* The scalar of an ECPrivateKey (SEC 1 C.4): version 1, the key, then maybe the curve and the
	   public key. named is whether the curve is already known to be P-256. */
	[[nodiscard]] auto read_sec1(ca::tls::impl::der_reader& fields, const bool named, held& key) noexcept -> parsed {

		const ca::span<const ca::byte> scalar = fields.element(ca::tls::impl::DER_OCTET_STRING);
		bool known = named;
		if (fields.next() == DER_FIRST) {
			ca::tls::impl::der_reader curve{fields.element(DER_FIRST)};
			const ca::span<const ca::byte> name = curve.element(ca::tls::impl::DER_OBJECT);
			if (!curve.ok())
				return parsed::wrong;
			if (!is(name, PRIME256V1))
				return parsed::other;
			known = true;
		}
		if (!fields.ok())
			return parsed::wrong;
		if (!known || scalar.size() != KEY)
			return parsed::other;
		if (!ca::tls::impl::p256_is_scalar(scalar))
			return parsed::wrong;
		for (ca::usz i = 0U; i < KEY; ++i)
			key._secret[i] = scalar[i];
		key._kind = OF_P256;
		return parsed::ours;
	}

	/* The fields of an RSAPrivateKey (RFC 8017 A.1.2) after its version, which is 0: two primes
	   and no more. other for a modulus under 2048 bits or over 4096. */
	[[nodiscard]] auto read_rsa(ca::tls::impl::der_reader& fields, ca::tls::impl::rsa_private& key) noexcept -> parsed {

		const ca::span<const ca::byte> modulus = fields.positive();
		const ca::span<const ca::byte> exponent = fields.positive();
		(void)fields.positive();
		const ca::span<const ca::byte> first = fields.positive();
		const ca::span<const ca::byte> second = fields.positive();
		const ca::span<const ca::byte> first_exponent = fields.positive();
		const ca::span<const ca::byte> second_exponent = fields.positive();
		const ca::span<const ca::byte> coefficient = fields.positive();
		if (!fields.ok() || !fields.empty())
			return parsed::wrong;
		if (modulus.size() < RSA_MIN || modulus.size() > ca::tls::impl::RSA_MAX)
			return parsed::other;
		return key.begin(modulus, exponent, first, second, first_exponent, second_exponent, coefficient) ? parsed::rsa : parsed::wrong;
	}

	/* A key of ours out of PKCS #8 (RFC 5208 5, RFC 8410 7), SEC 1 or PKCS #1; other for what is
	   well made but of another kind: another curve, an RSA key of a size TLS has no use of. An
	   RSA key goes to rsa, the others to key. */
	[[nodiscard]] auto read_key(const ca::span<const ca::byte> der, held& key, ca::tls::impl::rsa_private& rsa) noexcept -> parsed {

		ca::tls::impl::der_reader outer{der};
		ca::tls::impl::der_reader fields{outer.element(ca::tls::impl::DER_SEQUENCE)};
		const ca::span<const ca::byte> version = fields.element(ca::tls::impl::DER_INTEGER);
		if (!outer.ok() || !outer.empty() || !fields.ok() || version.size() != 1U)
			return parsed::wrong;
		if (fields.next() == ca::tls::impl::DER_OCTET_STRING)
			return version[0U] == 1U ? read_sec1(fields, false, key) : parsed::wrong;
		if (fields.next() == ca::tls::impl::DER_INTEGER)
			return version[0U] == 0U ? read_rsa(fields, rsa) : parsed::other;
		if (fields.next() != ca::tls::impl::DER_SEQUENCE)
			return parsed::other;
		ca::tls::impl::der_reader algorithm{fields.element(ca::tls::impl::DER_SEQUENCE)};
		const ca::span<const ca::byte> name = algorithm.element(ca::tls::impl::DER_OBJECT);
		ca::tls::impl::der_reader inner{fields.element(ca::tls::impl::DER_OCTET_STRING)};
		if (!fields.ok() || !algorithm.ok())
			return parsed::wrong;
		if (is(name, ED25519)) {
			const ca::span<const ca::byte> seed = inner.element(ca::tls::impl::DER_OCTET_STRING);
			if (!inner.ok() || !inner.empty() || seed.size() != KEY || !algorithm.empty())
				return parsed::wrong;
			for (ca::usz i = 0U; i < KEY; ++i)
				key._secret[i] = seed[i];
			ca::tls::impl::ed25519_public(key._secret, key._public);
			key._kind = OF_ED25519;
			return parsed::ours;
		}
		if (is(name, RSA)) {
			(void)algorithm.element(DER_NULL);
			ca::tls::impl::der_reader pair{inner.element(ca::tls::impl::DER_SEQUENCE)};
			const ca::span<const ca::byte> zero = pair.element(ca::tls::impl::DER_INTEGER);
			if (!algorithm.ok() || !algorithm.empty() || !inner.ok() || !inner.empty() || !pair.ok() || zero.size() != 1U)
				return parsed::wrong;
			return zero[0U] == 0U ? read_rsa(pair, rsa) : parsed::other;
		}
		if (!is(name, EC_KEY))
			return parsed::other;
		const ca::span<const ca::byte> curve = algorithm.element(ca::tls::impl::DER_OBJECT);
		if (!algorithm.ok())
			return parsed::wrong;
		if (!is(curve, PRIME256V1))
			return parsed::other;
		ca::tls::impl::der_reader pair{inner.element(ca::tls::impl::DER_SEQUENCE)};
		const ca::span<const ca::byte> one = pair.element(ca::tls::impl::DER_INTEGER);
		if (!inner.ok() || !pair.ok() || one.size() != 1U || one[0U] != 1U)
			return parsed::wrong;
		const parsed read = read_sec1(pair, true, key);
		return read == parsed::other ? parsed::wrong : read;
	}

	[[nodiscard]] auto load_key(void* const provider, const ca::span<const ca::byte> der) noexcept -> ca::result<ca::tls::private_key> {

		const auto block = ca::heap{}.allocate(sizeof(held_rsa), alignof(ca::u64));
		if (!block) [[unlikely]]
			return block.propagate();
		held_rsa* const rsa = static_cast<held_rsa*>(block->data());
		rsa->_kind = OF_RSA;
		held read{};
		const parsed kind = read_key(der, read, rsa->_key);
		if (kind == parsed::rsa)
			return ca::tls::private_key{handle_of(reinterpret_cast<held*>(rsa)), ca::tls::signature_scheme::rsa_pss_rsae_sha256};
		free_held(reinterpret_cast<held*>(rsa));
		if (kind == parsed::ours) {
			const auto key = new_held(read._kind);
			if (key)
				**key = read;
			ca::wipe_bytes(&read, sizeof(read));
			if (!key) [[unlikely]]
				return key.propagate();
			const bool edwards = (*key)->_kind == OF_ED25519;
			return ca::tls::private_key{handle_of(*key), edwards ? ca::tls::signature_scheme::ed25519 : ca::tls::signature_scheme::ecdsa_secp256r1_sha256};
		}
		ca::wipe_bytes(&read, sizeof(read));
		if (rest_of(provider).holds())
			return rest_of(provider).load_key(der);
		if (kind == parsed::other)
			return ca::failure{ca::errc::not_supported};
		return ca::failure{ca::errc::invalid_argument};
	}

	[[nodiscard]] auto sign(void* const provider, const ca::tls::private_key& key, const ca::span<const ca::byte> content, const ca::span<ca::byte> signature) noexcept -> ca::result<ca::usz> {

		if (!is_ours(key._handle)) {
			if (!rest_of(provider).holds())
				return ca::failure{ca::errc::not_supported};
			return rest_of(provider).sign(key, content, signature);
		}
		const held& ours = held_of(key._handle);
		if (ours._kind == OF_ED25519 && signature.size() >= 2U * KEY) {
			ca::tls::impl::ed25519_sign(ours._secret, ours._public, content, signature);
			return 2U * KEY;
		}
		if (ours._kind == OF_P256 && signature.size() >= ca::tls::impl::ECDSA_P256_MAX)
			return ca::tls::impl::ecdsa_p256_sign(ours._secret, content, signature);
		if (ours._kind == OF_RSA) {
			const ca::tls::impl::rsa_private& rsa = reinterpret_cast<const held_rsa&>(ours)._key;
			ca::byte salt[ca::tls::impl::RSA_SALT];
			if (signature.size() < rsa.size())
				return ca::failure{ca::errc::invalid_argument};
			const auto drawn = ca::sys::getentropy(salt);
			if (!drawn) [[unlikely]]
				return drawn.propagate();
			if (!rsa.sign_pss(content, salt, signature.prefix(rsa.size()))) [[unlikely]]
				return ca::failure{ca::errc::invalid_argument};
			return rsa.size();
		}
		return ca::failure{ca::errc::invalid_argument};
	}


	// -- CERTIFICATES -------------------------------------------------------

	/* Where systems keep the certificates they trust, as one PEM file: Debian's, Fedora's,
	   openSUSE's, then Alpine's, the BSDs' and macOS's. */
	constexpr const char* BUNDLES[] = {
		"/etc/ssl/certs/ca-certificates.crt",
		"/etc/pki/tls/certs/ca-bundle.crt",
		"/etc/ssl/ca-bundle.pem",
		"/etc/ssl/cert.pem",
	};

	/* No bundle is this large: the size past which a file is not read. */
	constexpr ca::usz MAX_BUNDLE = 8U << 20U;

	/* Trusts the certificates of the PEM file at path; false when there is no such file. One
	   that is not well made is passed over, as are those of a file that cannot be read whole. */
	[[nodiscard]] auto add_file(ca::tls::impl::certificate_store& store, const char* const path) noexcept -> bool {

		const auto file = ca::sys::open(path, ca::fs::access::READ_ONLY | ca::fs::cloexec_t::OPEN_VALUE, 0U);
		if (!file)
			return false;
		const auto status = ca::sys::fstat(*file);
		const ca::usz size = status && status->size() <= MAX_BUNDLE ? static_cast<ca::usz>(status->size()) : 0U;
		const auto block = ca::heap{}.allocate(size + 1U, alignof(ca::u64));
		if (block) {
			char* const text = static_cast<char*>(block->data());
			ca::usz filled = 0U;
			while (filled < size) {
				const auto taken = ca::sys::read(*file, ca::span<ca::byte>{reinterpret_cast<ca::byte*>(text) + filled, size - filled});
				if (!taken || *taken == 0U)
					break;
				filled += *taken;
			}
			ca::sv::str rest{text, filled == size ? size : 0U};
			for (auto one = ca::tls::impl::next_pem(rest); one; one = ca::tls::impl::next_pem(rest)) {
				if (one->_label != "CERTIFICATE")
					continue;
				const ca::usz room = one->_base64.size() / 4U * 3U + 3U;
				const auto der = ca::heap{}.allocate(room, alignof(ca::u64));
				if (!der)
					break;
				const ca::span<ca::byte> decoded{static_cast<ca::byte*>(der->data()), room};
				const auto length = ca::tls::impl::decode_base64(one->_base64, decoded);
				if (length)
					(void)store.add(decoded.prefix(*length));
				ca::heap{}.deallocate(ca::allocation{decoded.data(), room}, alignof(ca::u64));
			}
			ca::heap{}.deallocate(ca::allocation{text, size + 1U}, alignof(ca::u64));
		}
		(void)ca::sys::close(*file);
		return true;
	}

	[[nodiscard]] auto store_of(void* const roots) noexcept -> ca::tls::impl::certificate_store& {
		return *static_cast<ca::tls::impl::certificate_store*>(roots);
	}

	/* The system's are those of the file SSL_CERT_FILE names, or of the first bundle there is. */
	[[nodiscard]] auto new_roots(void*, const bool of_system) noexcept -> ca::result<void*> {

		const auto block = ca::heap{}.allocate(sizeof(ca::tls::impl::certificate_store), alignof(ca::tls::impl::certificate_store));
		if (!block) [[unlikely]]
			return block.propagate();
		ca::tls::impl::certificate_store* const store = ca::construct_at(static_cast<ca::tls::impl::certificate_store*>(block->data()));
		if (!of_system)
			return store;
		const auto named = ca::sys::getenv("SSL_CERT_FILE");
		if (named && !named->empty()) {
			(void)add_file(*store, named->data());
			return store;
		}
		for (const char* const path : BUNDLES)
			if (add_file(*store, path))
				break;
		return store;
	}

	[[nodiscard]] auto add_root(void*, void* const roots, const ca::span<const ca::byte> der) noexcept -> ca::result<void> {
		return store_of(roots).add(der);
	}

	auto free_roots(void*, void* const roots) noexcept -> void {

		store_of(roots).end();
		ca::heap{}.deallocate(ca::allocation{roots, sizeof(ca::tls::impl::certificate_store)}, alignof(ca::tls::impl::certificate_store));
	}

	/* The key of the server's certificate, a copy: what verify takes. */
	[[nodiscard]] auto verify_chain(void*, void* const roots, const ca::borrowed_slice<const ca::span<const ca::byte>> chain, const ca::sv::str name) noexcept -> ca::result<void*, ca::tls::alert> {

		ca::tls::impl::certificate leaf;
		const ca::i64 now = ca::sys::now(ca::sys::clock::realtime) / 1000000000;
		const auto judged = store_of(roots).judge(chain, name, now, leaf);
		if (!judged)
			return ca::failure{judged.error()};
		const auto block = ca::heap{}.allocate(sizeof(held_public), alignof(ca::u64));
		if (!block) [[unlikely]]
			return ca::failure{ca::tls::alert::internal_error};
		held_public* const key = ca::construct_at(static_cast<held_public*>(block->data()));
		key->_kind = OF_PUBLIC;
		key->_size = 0U;
		 key->_key = leaf._key_kind;
		if (leaf._key_kind == ca::tls::impl::key_kind::rsa) {
			if (!key->_rsa.begin(leaf._key, leaf._exponent))
				key->_key = ca::tls::impl::key_kind::unknown;
		}
		else if (leaf._key.size() <= sizeof(key->_bytes)) {
			key->_size = leaf._key.size();
			ca::copy_bytes(key->_bytes, leaf._key.data(), leaf._key.size());
		}
		return handle_of(reinterpret_cast<held*>(key));
	}

	/* A key signs one way: the scheme must be its kind's. */
	[[nodiscard]] auto verify(void*, void* const key, const ca::tls::signature_scheme scheme, const ca::span<const ca::byte> content, const ca::span<const ca::byte> signature) noexcept -> ca::result<void> {

		using kind = ca::tls::impl::key_kind;
		bool good = false;
		if (is_ours(key) && held_of(key)._kind == OF_PUBLIC) {
			const held_public& ours = reinterpret_cast<const held_public&>(held_of(key));
			const ca::span<const ca::byte> point{ours._bytes, ours._size};
			switch (scheme) {
			case ca::tls::signature_scheme::ecdsa_secp256r1_sha256:
				good = ours._key == kind::p256 && ca::tls::impl::ecdsa_p256_verify(point, content, signature);
				break;
			case ca::tls::signature_scheme::ecdsa_secp384r1_sha384:
				good = ours._key == kind::p384 && ca::tls::impl::ecdsa_p384_verify(point, content, signature);
				break;
			case ca::tls::signature_scheme::rsa_pss_rsae_sha256:
				good = ours._key == kind::rsa && ours._rsa.verify_pss(content, signature);
				break;
			case ca::tls::signature_scheme::ed25519:
				good = ours._key == kind::ed25519 && ca::tls::impl::ed25519_verify(point, content, signature);
				break;
			}
		}
		if (!good)
			return ca::failure{ca::errc::invalid_argument};
		return ca::result<void>{};
	}

	constexpr ca::tls::crypto_table TABLE{
		sha256_begin, sha256_add, sha256_end, aead_begin, aead_end, seal, open, agree, load_key, free_key, sign,
		offer, complete, new_roots, add_root, free_roots, verify_chain, verify,
	};

} // namespace


[[nodiscard]] auto ca::tls::native::crypto(void) noexcept -> ca::tls::crypto {
	return ca::tls::crypto{TABLE, &_rest};
}
