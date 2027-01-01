#include "1-primitives/integers/u128.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/fill_bytes.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/disclosed.hpp"
#include "5-collections/tls/impl/rsa.hpp"
#include "5-collections/tls/impl/sha256.hpp"
#include "5-collections/tls/impl/sha512.hpp"


namespace {

	using number = ca::tls::impl::wide_number;

	constexpr ca::usz HASH = 32U;
	constexpr ca::usz SALT = ca::tls::impl::RSA_SALT;
	constexpr ca::usz MAX = ca::tls::impl::RSA_MAX;
	constexpr ca::usz MIN_BITS = 2048U;
	constexpr ca::usz MAX_BITS = 4096U;
	constexpr ca::usz HALF = number::LIMBS / 2U;

	auto sha256_of(const ca::span<const ca::byte> first, const ca::span<const ca::byte> second, const ca::span<const ca::byte> third, ca::byte* const out) noexcept -> void {

		ca::tls::impl::sha256 hash;
		hash.begin();
		hash.add(first);
		hash.add(second);
		hash.add(third);
		hash.end(ca::span<ca::byte>{out, HASH});
	}

	/* MGF1 with SHA-256 (RFC 8017 B.2.1), xored into mask. */
	auto mask_with(const ca::byte* const seed, const ca::span<ca::byte> mask) noexcept -> void {
		for (ca::usz at = 0U, counter = 0U; at < mask.size(); at += HASH, ++counter) {
			const ca::byte number[4] = {0U, 0U, static_cast<ca::byte>(counter >> 8U), static_cast<ca::byte>(counter)};
			ca::byte block[HASH];
			sha256_of(ca::span<const ca::byte>{seed, HASH}, number, {}, block);
			for (ca::usz i = 0U; i < HASH && at + i < mask.size(); ++i)
				mask[at + i] = static_cast<ca::byte>(mask[at + i] ^ block[i]);
		}
	}

	/* The hash that ends an encoded message: of eight zeros, the content's hash and the salt
	   (RFC 8017 9.1.1, 5 and 6). */
	auto salted(const ca::span<const ca::byte> content, const ca::span<const ca::byte> salt, ca::byte* const out) noexcept -> void {

		const ca::byte zeros[8] = {};
		ca::byte digest[HASH];
		sha256_of(content, {}, {}, digest);
		sha256_of(zeros, digest, salt, out);
	}

	/* The hash of content into out; how many bytes. */
	[[nodiscard]] auto digest_of(const ca::tls::impl::rsa_hash hash, const ca::span<const ca::byte> content, ca::byte* const out) noexcept -> ca::usz {

		if (hash == ca::tls::impl::rsa_hash::sha256) {
			sha256_of(content, {}, {}, out);
			return HASH;
		}
		const ca::usz size = hash == ca::tls::impl::rsa_hash::sha384 ? 48U : 64U;
		ca::tls::impl::sha512 wide;
		if (size == 48U)
			wide.begin_384();
		else
			wide.begin();
		wide.add(content);
		wide.end(ca::span<ca::byte>{out, size});
		return size;
	}

} // namespace


// -- RSA PUBLIC -------------------------------------------------------------

[[nodiscard]] auto ca::tls::impl::rsa_public::begin(const ca::span<const ca::byte> modulus, const ca::span<const ca::byte> exponent) noexcept -> bool {

	if (exponent.empty() || exponent.size() > 8U || exponent[0U] == 0U || !_modulus.begin(modulus))
		return false;
	_exponent = 0U;
	for (const ca::byte digit : exponent)
		_exponent = _exponent << 8U | digit;
	return _modulus.bits() >= MIN_BITS && _modulus.bits() <= MAX_BITS && _exponent >= 3U && (_exponent & 1U) != 0U;
}

[[nodiscard]] auto ca::tls::impl::rsa_public::apply(const ca::span<const ca::byte> signature, const ca::span<ca::byte> out) const noexcept -> bool {

	number s;
	if (signature.size() != this->size() || !_modulus.read(s, signature))
		return false;
	_modulus.enter(s, s);
	_modulus.power_public(s, s, _exponent);
	_modulus.leave(s, s);
	ca::tls::impl::wide_modulus::write(out.prefix(this->size()), s);
	return true;
}

/* RFC 8017 9.1.2, on the bytes of 8.1.2: the encoded message is one bit shorter than the
   modulus, and so one byte shorter when the modulus is a whole number of bytes and a bit. */
[[nodiscard]] auto ca::tls::impl::rsa_public::verify_pss(const ca::span<const ca::byte> content, const ca::span<const ca::byte> signature) const noexcept -> bool {

	ca::byte whole[MAX];
	if (!this->apply(signature, whole))
		return false;
	const ca::usz bits = _modulus.bits() - 1U;
	const ca::usz size = (bits + 7U) / 8U;
	const ca::byte* const message = whole + (this->size() - size);
	if (this->size() > MAX || size < HASH + SALT + 2U || (size != this->size() && whole[0] != 0U))
		return false;
	const ca::usz masked = size - HASH - 1U;
	const ca::byte unused = static_cast<ca::byte>(0xffU << (8U - (8U * size - bits)) & 0xffU);
	if (message[size - 1U] != 0xbcU || (8U * size != bits && (message[0] & unused) != 0U))
		return false;
	ca::byte data[MAX];
	ca::copy_bytes(data, message, masked);
	mask_with(message + masked, ca::span<ca::byte>{data, masked});
	if (8U * size != bits)
		data[0] = static_cast<ca::byte>(data[0] & ~unused);
	const ca::usz padding = masked - SALT - 1U;
	for (ca::usz i = 0U; i < padding; ++i)
		if (data[i] != 0U)
			return false;
	if (data[padding] != 1U)
		return false;
	ca::byte expected[HASH];
	salted(content, ca::span<const ca::byte>{data + padding + 1U, SALT}, expected);
	ca::byte different = 0U;
	for (ca::usz i = 0U; i < HASH; ++i)
		different |= static_cast<ca::byte>(expected[i] ^ message[masked + i]);
	return different == 0U;
}

/* RFC 8017 8.2.2 the way 9.2 notes: the one encoding there is of the content's hash is made
   and compared whole, so that nothing is parsed. */
[[nodiscard]] auto ca::tls::impl::rsa_public::verify_pkcs1(const ca::tls::impl::rsa_hash hash, const ca::span<const ca::byte> content, const ca::span<const ca::byte> signature) const noexcept -> bool {

	constexpr ca::byte prefix[19] = {0x30U, 0x31U, 0x30U, 0x0dU, 0x06U, 0x09U, 0x60U, 0x86U, 0x48U, 0x01U, 0x65U, 0x03U, 0x04U, 0x02U, 0x01U, 0x05U, 0x00U, 0x04U, 0x20U};
	ca::byte whole[MAX];
	if (!this->apply(signature, whole))
		return false;
	ca::byte expected[MAX];
	const ca::usz size = this->size();
	ca::byte digest[64];
	const ca::usz wide = digest_of(hash, content, digest);
	if (size > MAX || size < sizeof(prefix) + wide + 11U)
		return false;
	const ca::usz filled = size - sizeof(prefix) - wide;
	ca::fill_bytes(expected, 0xffU, filled);
	          expected[0] = 0U;
	          expected[1] = 1U;
	expected[filled - 1U] = 0U;
	ca::copy_bytes(expected + filled, prefix, sizeof(prefix));
	 expected[filled + 1U] = static_cast<ca::byte>(0x11U + wide);
	expected[filled + 14U] = static_cast<ca::byte>(1U + static_cast<ca::usz>(hash));
	expected[filled + 18U] = static_cast<ca::byte>(wide);
	ca::copy_bytes(expected + filled + sizeof(prefix), digest, wide);
	ca::byte different = 0U;
	for (ca::usz i = 0U; i < size; ++i)
		different |= static_cast<ca::byte>(expected[i] ^ whole[i]);
	return different == 0U;
}


// -- RSA PRIVATE ------------------------------------------------------------

[[nodiscard]] auto ca::tls::impl::rsa_private::begin(const ca::span<const ca::byte> modulus, const ca::span<const ca::byte> exponent, const ca::span<const ca::byte> first, const ca::span<const ca::byte> second, const ca::span<const ca::byte> first_exponent, const ca::span<const ca::byte> second_exponent, const ca::span<const ca::byte> coefficient) noexcept -> bool {

	bool sound = _public.begin(modulus, exponent) && _first.begin(first) && _second.begin(second);
	sound = sound && _first.size() <= HALF && _second.size() <= HALF;
	sound = sound && first_exponent.size() <= 8U * _first.size() && second_exponent.size() <= 8U * _second.size() && coefficient.size() <= 8U * _first.size();
	sound = sound && ca::tls::impl::disclosed(_first.read(_first_exponent, first_exponent));
	sound = sound && ca::tls::impl::disclosed(_second.read(_second_exponent, second_exponent));
	sound = sound && ca::tls::impl::disclosed(_first.read(_coefficient, coefficient));
	if (sound) {
		_first.enter(_coefficient, _coefficient);
		number two{};
		number root{};
		two._limbs[0] = 2U;
		        sound = this->_power(root, two);
		ca::wipe_bytes(&root, sizeof(root));
	}
	if (!sound)
		this->end();
	return sound;
}

auto ca::tls::impl::rsa_private::end(void) noexcept -> void {
	ca::wipe_bytes(this, sizeof(self));
}

/* m1 and m2 are the powers modulo each prime; h is (m1 - m2) times the coefficient modulo the
   first prime, and the result m2 + h times the second prime, a product of plain numbers. */
[[nodiscard]] auto ca::tls::impl::rsa_private::_power(number& out, const number& a) const noexcept -> bool {

	const ca::tls::impl::wide_modulus& whole = _public.modulus();
	number m1{};
	number m2{};
	number h{};
	_first.reduce(m1, a._limbs, whole.size());
	_first.enter(m1, m1);
	_first.power(m1, m1, _first_exponent);
	_first.leave(m1, m1);
	_second.reduce(m2, a._limbs, whole.size());
	_second.enter(m2, m2);
	_second.power(m2, m2, _second_exponent);
	_second.leave(m2, m2);
	_first.reduce(h, m2._limbs, _second.size());
	_first.subtract(h, m1, h);
	_first.multiply(h, h, _coefficient);
	number result = m2;
	for (ca::usz i = 0U; i < _first.size(); ++i) {
		ca::u64 carry = 0U;
		for (ca::usz j = 0U; j < _second.size(); ++j) {
			const ca::u128 wide = static_cast<ca::u128>(h._limbs[i]) * _second.value()._limbs[j] + result._limbs[i + j] + carry;
			result._limbs[i + j] = static_cast<ca::u64>(wide);
			               carry = static_cast<ca::u64>(wide >> 64U);
		}
		for (ca::usz j = i + _second.size(); j < number::LIMBS; ++j) {
			const ca::u128 wide = static_cast<ca::u128>(result._limbs[j]) + carry;
			result._limbs[j] = static_cast<ca::u64>(wide);
			           carry = static_cast<ca::u64>(wide >> 64U);
		}
	}
	ca::u64 borrow = 0U;
	for (ca::usz i = 0U; i < number::LIMBS; ++i) {
		const ca::u128 difference = static_cast<ca::u128>(result._limbs[i]) - whole.value()._limbs[i] - borrow;
		borrow = static_cast<ca::u64>(difference >> 64U) & 1U;
	}
	number again{};
	whole.enter(again, result);
	whole.power_public(again, again, _public.exponent());
	whole.leave(again, again);
	ca::u64 different = borrow ^ 1U;
	for (ca::usz i = 0U; i < number::LIMBS; ++i)
		different |= again._limbs[i] ^ a._limbs[i];
	const bool sound = ca::tls::impl::disclosed(different) == 0U;
	out = sound ? result : number{};
	ca::wipe_bytes(&m1, sizeof(m1));
	ca::wipe_bytes(&m2, sizeof(m2));
	ca::wipe_bytes(&h, sizeof(h));
	ca::wipe_bytes(&result, sizeof(result));
	return sound;
}

/* RFC 8017 9.1.1 then 8.1.1. */
[[nodiscard]] auto ca::tls::impl::rsa_private::sign_pss(const ca::span<const ca::byte> content, const ca::span<const ca::byte> salt, const ca::span<ca::byte> signature) const noexcept -> bool {

	const ca::usz bits = _public.modulus().bits() - 1U;
	const ca::usz size = (bits + 7U) / 8U;
	if (salt.size() != SALT || signature.size() != this->size() || this->size() > MAX || size < HASH + SALT + 2U)
		return false;
	ca::byte message[MAX] = {};
	const ca::usz masked = size - HASH - 1U;
	message[masked - SALT - 1U] = 1U;
	ca::copy_bytes(message + masked - SALT, salt.data(), SALT);
	salted(content, salt, message + masked);
	mask_with(message + masked, ca::span<ca::byte>{message, masked});
	        message[0] = static_cast<ca::byte>(message[0] & (0xffU >> (8U * size - bits)));
	message[size - 1U] = 0xbcU;
	number plain{};
	number root{};
	ca::tls::impl::wide_modulus::load(plain, ca::span<const ca::byte>{message, size});
	const bool sound = this->_power(root, plain);
	ca::tls::impl::wide_modulus::write(signature, root);
	ca::wipe_bytes(message, sizeof(message));
	ca::wipe_bytes(&plain, sizeof(plain));
	ca::wipe_bytes(&root, sizeof(root));
	return sound;
}
