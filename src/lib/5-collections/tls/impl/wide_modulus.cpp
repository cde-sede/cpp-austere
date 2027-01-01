#include "1-primitives/integers/u128.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "1-primitives/utility/opaque.hpp"
#include "5-collections/tls/impl/disclosed.hpp"
#include "5-collections/tls/impl/wide_modulus.hpp"


namespace {

	using number = ca::tls::impl::wide_number;

	constexpr ca::usz LIMBS = number::LIMBS;

	/* All ones when a is under b, else zero; out is a - b modulo 2^(64 size). */
	[[nodiscard]] auto subtract_whole(number& out, const number& a, const number& b, const ca::usz size) noexcept -> ca::u64 {

		ca::u64 borrow = 0U;
		for (ca::usz i = 0U; i < size; ++i) {
			const ca::u128 difference = static_cast<ca::u128>(a._limbs[i]) - b._limbs[i] - borrow;
			out._limbs[i] = static_cast<ca::u64>(difference);
			       borrow = static_cast<ca::u64>(difference >> 64U) & 1U;
		}
		return 0U - borrow;
	}

	/* b when mask is all ones, a when it is zero. */
	auto choose(number& out, const number& a, const number& b, const ca::u64 mask, const ca::usz size) noexcept -> void {

		const ca::u64 all = ca::opaque(mask);
		for (ca::usz i = 0U; i < size; ++i)
			out._limbs[i] = (a._limbs[i] & ~all) | (b._limbs[i] & all);
	}

} // namespace


[[nodiscard]] auto ca::tls::impl::wide_modulus::bits(void) const noexcept -> ca::usz {

	ca::u64 top = _value._limbs[_size - 1U];
	ca::usz count = 64U * (_size - 1U);
	for (; top != 0U; top >>= 1U)
		++count;
	return count;
}

/* 2^(64 size) by doubling 1 that many times, then its square as 2, in Montgomery form, to the
   power 64 size. */
[[nodiscard]] auto ca::tls::impl::wide_modulus::begin(const ca::span<const ca::byte> bytes) noexcept -> bool {

	if (bytes.size() <= 8U || bytes.size() > 8U * LIMBS)
		return false;
	if (ca::tls::impl::disclosed(bytes[0U] == 0U) || ca::tls::impl::disclosed((bytes[bytes.size() - 1U] & 1U) == 0U))
		return false;
	self::load(_value, bytes);
	_size = (bytes.size() + 7U) / 8U;
	ca::u64 inverse = 1U;
	for (int i = 0; i < 6; ++i)
		inverse *= 2U - _value._limbs[0] * inverse;
	_negative_inverse = 0U - inverse;
	number power{};
	power._limbs[0] = 1U;
	for (ca::usz i = 0U; i < 64U * _size; ++i)
		this->add(power, power, power);
	_one = power;
	this->add(power, power, power);
	number result = _one;
	const ca::usz exponent = 64U * _size;
	for (ca::usz bit = 16U; bit-- != 0U;) {
		this->multiply(result, result, result);
		if ((exponent >> bit & 1U) != 0U)
			this->multiply(result, result, power);
	}
	_square = result;
	ca::wipe_bytes(&power, sizeof(power));
	ca::wipe_bytes(&result, sizeof(result));
	return true;
}

auto ca::tls::impl::wide_modulus::end(void) noexcept -> void {
	ca::wipe_bytes(this, sizeof(self));
}

auto ca::tls::impl::wide_modulus::add(number& out, const number& a, const number& b) const noexcept -> void {

	number sum{};
	ca::u64 carry = 0U;
	for (ca::usz i = 0U; i < _size; ++i) {
		const ca::u128 wide = static_cast<ca::u128>(a._limbs[i]) + b._limbs[i] + carry;
		sum._limbs[i] = static_cast<ca::u64>(wide);
		        carry = static_cast<ca::u64>(wide >> 64U);
	}
	number less{};
	const ca::u64 under = subtract_whole(less, sum, _value, _size);
	choose(sum, less, sum, under & (carry - 1U), _size);
	out = sum;
	ca::wipe_bytes(&sum, sizeof(sum));
	ca::wipe_bytes(&less, sizeof(less));
}

auto ca::tls::impl::wide_modulus::subtract(number& out, const number& a, const number& b) const noexcept -> void {

	number difference{};
	const ca::u64 under = ca::opaque(subtract_whole(difference, a, b, _size));
	ca::u64 carry = 0U;
	for (ca::usz i = 0U; i < _size; ++i) {
		const ca::u128 wide = static_cast<ca::u128>(difference._limbs[i]) + (_value._limbs[i] & under) + carry;
		difference._limbs[i] = static_cast<ca::u64>(wide);
		               carry = static_cast<ca::u64>(wide >> 64U);
	}
	out = difference;
	ca::wipe_bytes(&difference, sizeof(difference));
}

auto ca::tls::impl::wide_modulus::multiply(number& out, const number& a, const number& b) const noexcept -> void {

	ca::u64 t[LIMBS + 2U] = {};
	const ca::usz size = _size;
	for (ca::usz i = 0U; i < size; ++i) {
		const ca::u64 by = b._limbs[i];
		ca::u64 carry = 0U;
		for (ca::usz j = 0U; j < size; ++j) {
			const ca::u128 wide = static_cast<ca::u128>(a._limbs[j]) * by + t[j] + carry;
			 t[j] = static_cast<ca::u64>(wide);
			carry = static_cast<ca::u64>(wide >> 64U);
		}
		ca::u128 top = static_cast<ca::u128>(t[size]) + carry;
		     t[size] = static_cast<ca::u64>(top);
		t[size + 1U] = static_cast<ca::u64>(top >> 64U);
		const ca::u64 factor = t[0] * _negative_inverse;
		carry = static_cast<ca::u64>((static_cast<ca::u128>(factor) * _value._limbs[0] + t[0]) >> 64U);
		for (ca::usz j = 1U; j < size; ++j) {
			const ca::u128 wide = static_cast<ca::u128>(factor) * _value._limbs[j] + t[j] + carry;
			t[j - 1U] = static_cast<ca::u64>(wide);
			    carry = static_cast<ca::u64>(wide >> 64U);
		}
		         top = static_cast<ca::u128>(t[size]) + carry;
		t[size - 1U] = static_cast<ca::u64>(top);
		     t[size] = t[size + 1U] + static_cast<ca::u64>(top >> 64U);
	}
	number whole{};
	for (ca::usz i = 0U; i < size; ++i)
		whole._limbs[i] = t[i];
	number less{};
	const ca::u64 under = subtract_whole(less, whole, _value, size);
	choose(whole, less, whole, under & (t[size] - 1U), size);
	out = whole;
	ca::wipe_bytes(t, sizeof(t));
	ca::wipe_bytes(&whole, sizeof(whole));
	ca::wipe_bytes(&less, sizeof(less));
}

auto ca::tls::impl::wide_modulus::enter(number& out, const number& a) const noexcept -> void {
	this->multiply(out, a, _square);
}

auto ca::tls::impl::wide_modulus::leave(number& out, const number& a) const noexcept -> void {

	number plain{};
	plain._limbs[0] = 1U;
	this->multiply(out, a, plain);
}

auto ca::tls::impl::wide_modulus::power(number& out, const number& a, const number& exponent) const noexcept -> void {

	number table[16];
	table[0] = _one;
	table[1] = a;
	for (ca::usz i = 2U; i < 16U; ++i)
		this->multiply(table[i], table[i - 1U], a);
	number result = _one;
	number chosen{};
	for (ca::usz digit = 16U * _size; digit-- != 0U;) {
		for (int i = 0; i < 4; ++i)
			this->multiply(result, result, result);
		const ca::u64 four = exponent._limbs[digit / 16U] >> (4U * (digit % 16U)) & 15U;
		chosen = table[0];
		for (ca::u64 i = 1U; i < 16U; ++i) {
			const ca::u64 difference = i ^ four;
			choose(chosen, chosen, table[i], ((difference | (0U - difference)) >> 63U) - 1U, _size);
		}
		this->multiply(result, result, chosen);
	}
	out = result;
	ca::wipe_bytes(table, sizeof(table));
	ca::wipe_bytes(&result, sizeof(result));
	ca::wipe_bytes(&chosen, sizeof(chosen));
}

auto ca::tls::impl::wide_modulus::power_public(number& out, const number& a, const ca::u64 exponent) const noexcept -> void {

	const number base = a;
	number result = a;
	ca::usz bit = 63U;
	while ((exponent >> bit & 1U) == 0U)
		--bit;
	while (bit-- != 0U) {
		this->multiply(result, result, result);
		if ((exponent >> bit & 1U) != 0U)
			this->multiply(result, result, base);
	}
	out = result;
}

[[nodiscard]] auto ca::tls::impl::wide_modulus::read(number& out, const ca::span<const ca::byte> bytes) const noexcept -> bool {

	self::load(out, bytes);
	number less{};
	return subtract_whole(less, out, _value, _size) != 0U;
}

/* Horner's rule on limbs, the highest first: the sum so far times 2^64, which is one product by
   2^64 in Montgomery form, plus the next limb, which is under the modulus as any limb is. */
auto ca::tls::impl::wide_modulus::reduce(number& out, const ca::u64* const limbs, const ca::usz count) const noexcept -> void {

	number shift{};
	number limb{};
	number sum{};
	shift._limbs[1] = 1U;
	this->enter(shift, shift);
	for (ca::usz i = count; i-- != 0U;) {
		this->multiply(sum, sum, shift);
		limb._limbs[0] = limbs[i];
		this->add(sum, sum, limb);
	}
	out = sum;
	ca::wipe_bytes(&limb, sizeof(limb));
	ca::wipe_bytes(&sum, sizeof(sum));
}

auto ca::tls::impl::wide_modulus::write(const ca::span<ca::byte> bytes, const number& a) noexcept -> void {
	for (ca::usz i = 0U; i < bytes.size(); ++i)
		bytes[bytes.size() - 1U - i] = i < 8U * LIMBS ? static_cast<ca::byte>(a._limbs[i / 8U] >> (8U * (i % 8U))) : ca::byte{0U};
}

auto ca::tls::impl::wide_modulus::load(number& out, const ca::span<const ca::byte> bytes) noexcept -> void {

	out = number{};
	for (ca::usz i = 0U; i < bytes.size(); ++i)
		out._limbs[i / 8U] |= static_cast<ca::u64>(bytes[bytes.size() - 1U - i]) << (8U * (i % 8U));
}
