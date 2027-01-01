#include "1-primitives/integers/u128.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/fill_bytes.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "1-primitives/utility/opaque.hpp"
#include "5-collections/tls/impl/poly1305.hpp"


namespace {

	constexpr ca::usz BLOCK = 16U;

	[[nodiscard]] auto word_at(const ca::byte* const at) noexcept -> ca::u64 {

		ca::u64 word = 0U;
		for (ca::usz i = 0U; i < 8U; ++i)
			word |= static_cast<ca::u64>(at[i]) << (8U * i);
		return word;
	}

	auto put_word(ca::byte* const at, const ca::u64 word) noexcept -> void {
		for (ca::usz i = 0U; i < 8U; ++i)
			at[i] = static_cast<ca::byte>(word >> (8U * i));
	}

} // namespace


/* h = (h + block + high * 2^128) * r mod 2^130 - 5 for each whole block, h kept under 2^131 in two
   64-bit limbs and a small third. r's upper limb is a multiple of 4, so its products past 2^128
   come back down as 5/4 of it. */
auto ca::tls::impl::poly1305::_take(const ca::byte* data, ca::usz count, const ca::u64 high) noexcept -> void {

	const ca::u64 r0 = _r[0];
	const ca::u64 r1 = _r[1];
	const ca::u64 s1 = r1 + (r1 >> 2U);
	ca::u64 h0 = _h[0];
	ca::u64 h1 = _h[1];
	ca::u64 h2 = _h[2];
	for (; count != 0U; --count, data += BLOCK) {
		ca::u128 sum = static_cast<ca::u128>(h0) + word_at(data);
		 h0 = static_cast<ca::u64>(sum);
		sum = static_cast<ca::u128>(h1) + word_at(data + 8U) + static_cast<ca::u64>(sum >> 64U);
		 h1 = static_cast<ca::u64>(sum);
		h2 += static_cast<ca::u64>(sum >> 64U) + high;
		const ca::u128 d0 = static_cast<ca::u128>(h0) * r0 + static_cast<ca::u128>(h1) * s1;
		ca::u128 d1 = static_cast<ca::u128>(h0) * r1 + static_cast<ca::u128>(h1) * r0 + h2 * s1;
		h2 *= r0;
		h0 = static_cast<ca::u64>(d0);
		d1 += static_cast<ca::u64>(d0 >> 64U);
		h1 = static_cast<ca::u64>(d1);
		h2 += static_cast<ca::u64>(d1 >> 64U);
		const ca::u64 folded = (h2 >> 2U) * 5U;
		h2 &= 3U;
		sum = static_cast<ca::u128>(h0) + folded;
		 h0 = static_cast<ca::u64>(sum);
		sum = static_cast<ca::u128>(h1) + static_cast<ca::u64>(sum >> 64U);
		 h1 = static_cast<ca::u64>(sum);
		h2 += static_cast<ca::u64>(sum >> 64U);
	}
	_h[0] = h0;
	_h[1] = h1;
	_h[2] = h2;
}

auto ca::tls::impl::poly1305::begin(const ca::span<const ca::byte> key) noexcept -> void {

	  _r[0] = word_at(key.data()) & 0x0ffffffc0fffffffU;
	  _r[1] = word_at(key.data() + 8U) & 0x0ffffffc0ffffffcU;
	  _h[0] = 0U;
	  _h[1] = 0U;
	  _h[2] = 0U;
	_pad[0] = word_at(key.data() + 16U);
	_pad[1] = word_at(key.data() + 24U);
	  _held = 0U;
}

auto ca::tls::impl::poly1305::add(const ca::span<const ca::byte> bytes) noexcept -> void {

	const ca::byte* data = bytes.data();
	ca::usz left = bytes.size();
	if (_held != 0U) {
		const ca::usz room = BLOCK - _held;
		const ca::usz taken = left < room ? left : room;
		ca::copy_bytes(_block + _held, data, taken);
		_held += taken;
		data += taken;
		left -= taken;
		if (_held != BLOCK)
			return;
		this->_take(_block, 1U, 1U);
		_held = 0U;
	}
	this->_take(data, left / BLOCK, 1U);
	data += left - left % BLOCK;
	_held = left % BLOCK;
	ca::copy_bytes(_block, data, _held);
}

auto ca::tls::impl::poly1305::pad(void) noexcept -> void {

	if (_held == 0U)
		return;
	ca::fill_bytes(_block + _held, 0U, BLOCK - _held);
	this->_take(_block, 1U, 1U);
	_held = 0U;
}

auto ca::tls::impl::poly1305::end(const ca::span<ca::byte> tag) noexcept -> void {

	if (_held != 0U) {
		_block[_held] = 1U;
		ca::fill_bytes(_block + _held + 1U, 0U, BLOCK - _held - 1U);
		this->_take(_block, 1U, 0U);
	}
	ca::u128 sum = static_cast<ca::u128>(_h[0]) + 5U;
	const ca::u64 g0 = static_cast<ca::u64>(sum);
	sum = static_cast<ca::u128>(_h[1]) + static_cast<ca::u64>(sum >> 64U);
	const ca::u64 g1 = static_cast<ca::u64>(sum);
	const ca::u64 g2 = _h[2] + static_cast<ca::u64>(sum >> 64U);
	const ca::u64 past = ca::opaque(0U - (g2 >> 2U));
	const ca::u64 h0 = (_h[0] & ~past) | (g0 & past);
	const ca::u64 h1 = (_h[1] & ~past) | (g1 & past);
	sum = static_cast<ca::u128>(h0) + _pad[0];
	put_word(tag.data(), static_cast<ca::u64>(sum));
	sum = static_cast<ca::u128>(h1) + _pad[1] + static_cast<ca::u64>(sum >> 64U);
	put_word(tag.data() + 8U, static_cast<ca::u64>(sum));
	ca::wipe_bytes(this, sizeof(*this));
}
