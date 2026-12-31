#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "5-collections/digest/hmac_sha256.hpp"


ca::hmac_sha256::hmac_sha256(const ca::span<const ca::byte> key) noexcept
: _keyed{}, _inner{}, _outer{} {

	ca::byte block[ca::sha256::BLOCK] = {};
	if (key.size() > ca::sha256::BLOCK) {
		const digest_type hashed = ca::sha256::of(key);
		for (ca::usz i = 0U; i < ca::sha256::SIZE; ++i)
			block[i] = hashed[i];
	}
	else {
		for (ca::usz i = 0U; i < key.size(); ++i)
			block[i] = key[i];
	}
	for (ca::byte& value : block)
		value ^= 0x36U;
	_keyed.add(block);
	for (ca::byte& value : block)
		value ^= 0x36U ^ 0x5CU;
	_outer.add(block);
	_inner = _keyed;
}

auto ca::hmac_sha256::add(const ca::span<const ca::byte> data) noexcept -> self& {

	_inner.add(data);
	return *this;
}

[[nodiscard]] auto ca::hmac_sha256::finish(void) noexcept -> digest_type {

	const digest_type inner = _inner.finish();
	ca::sha256 outer = _outer;
	outer.add(inner);
	_inner = _keyed;
	return outer.finish();
}

[[nodiscard]] auto ca::hmac_sha256::of(const ca::span<const ca::byte> key, const ca::span<const ca::byte> message) noexcept -> digest_type {

	self mac{key};
	mac.add(message);
	return mac.finish();
}

[[nodiscard]] auto ca::hmac_sha256::verify(const ca::span<const ca::byte> key, const ca::span<const ca::byte> message, const ca::span<const ca::byte> tag) noexcept -> bool {

	if (tag.size() != ca::sha256::SIZE)
		return false;
	const digest_type expected = ca::hmac_sha256::of(key, message);
	ca::u32 difference = 0U;
	for (ca::usz i = 0U; i < ca::sha256::SIZE; ++i)
		difference |= static_cast<ca::u32>(expected[i] ^ tag[i]);
	return difference == 0U;
}
