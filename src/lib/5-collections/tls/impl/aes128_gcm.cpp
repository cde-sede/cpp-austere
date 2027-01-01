#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/aes128_gcm.hpp"
#include "5-collections/tls/impl/disclosed.hpp"
#include "5-collections/tls/impl/ghash.hpp"


namespace {

	constexpr ca::usz BLOCK = 16U;
	constexpr ca::usz NONCE = 12U;
	constexpr ca::usz BATCH = 8U * BLOCK;

	/* The counter block: the nonce, then count, big-endian. */
	auto put_counter(ca::byte* const block, const ca::span<const ca::byte> nonce, const ca::u32 count) noexcept -> void {

		ca::copy_bytes(block, nonce.data(), NONCE);
		for (ca::usz i = 0U; i < 4U; ++i)
			block[NONCE + i] = static_cast<ca::byte>(count >> (24U - 8U * i));
	}

} // namespace


auto ca::tls::impl::aes128_gcm::begin(const ca::span<const ca::byte> key, const bool instructions) noexcept -> void {

	_instructions = instructions;
	_cipher.begin(key, instructions);
	const ca::byte zeros[BLOCK] = {};
	_cipher.encrypt(zeros, _secret);
}

/* text xor the encrypted counter blocks, from count 2 on: count 1 masks the tag. */
auto ca::tls::impl::aes128_gcm::_run(const ca::span<const ca::byte> nonce, const ca::span<ca::byte> text) const noexcept -> void {

	ca::byte stream[BATCH];
	ca::u32 count = 2U;
	for (ca::usz at = 0U; at < text.size(); at += BATCH) {
		const ca::usz size = text.size() - at < BATCH ? text.size() - at : BATCH;
		const ca::usz blocks = (size + BLOCK - 1U) / BLOCK;
		for (ca::usz i = 0U; i < blocks; ++i)
			put_counter(stream + BLOCK * i, nonce, count++);
		_cipher.encrypt(ca::span<const ca::byte>{stream, blocks * BLOCK}, ca::span<ca::byte>{stream, blocks * BLOCK});
		ca::byte* const here = text.data() + at;
		ca::usz i = 0U;
		for (; i + sizeof(ca::u64) <= size; i += sizeof(ca::u64)) {
			ca::u64 word;
			ca::u64 mask;
			ca::copy_bytes(&word, here + i, sizeof(word));
			ca::copy_bytes(&mask, stream + i, sizeof(mask));
			word ^= mask;
			ca::copy_bytes(here + i, &word, sizeof(word));
		}
		for (; i < size; ++i)
			here[i] = static_cast<ca::byte>(here[i] ^ stream[i]);
	}
	ca::wipe_bytes(stream, sizeof(stream));
}

auto ca::tls::impl::aes128_gcm::_authenticate(const ca::span<const ca::byte> nonce, const ca::span<const ca::byte> header, const ca::span<const ca::byte> text, const ca::span<ca::byte> tag) const noexcept -> void {

	ca::tls::impl::ghash hash;
	hash.begin(_secret, _instructions);
	hash.add(header);
	hash.add(text);
	ca::byte sizes[BLOCK];
	for (ca::usz i = 0U; i < 8U; ++i) {
		     sizes[i] = static_cast<ca::byte>((static_cast<ca::u64>(header.size()) * 8U) >> (56U - 8U * i));
		sizes[8U + i] = static_cast<ca::byte>((static_cast<ca::u64>(text.size()) * 8U) >> (56U - 8U * i));
	}
	hash.add(sizes);
	hash.end(tag);
	ca::byte mask[BLOCK];
	put_counter(mask, nonce, 1U);
	_cipher.encrypt(mask, mask);
	for (ca::usz i = 0U; i < BLOCK; ++i)
		tag[i] = static_cast<ca::byte>(tag[i] ^ mask[i]);
	ca::wipe_bytes(mask, sizeof(mask));
}

auto ca::tls::impl::aes128_gcm::seal(const ca::span<const ca::byte> nonce, const ca::span<const ca::byte> header, const ca::span<ca::byte> text, const ca::span<ca::byte> tag) const noexcept -> void {

	this->_run(nonce, text);
	this->_authenticate(nonce, header, text, tag);
}

[[nodiscard]] auto ca::tls::impl::aes128_gcm::open(const ca::span<const ca::byte> nonce, const ca::span<const ca::byte> header, const ca::span<ca::byte> text, const ca::span<const ca::byte> tag) const noexcept -> bool {

	ca::byte expected[BLOCK];
	this->_authenticate(nonce, header, text, expected);
	ca::byte different = 0U;
	for (ca::usz i = 0U; i < BLOCK; ++i)
		different |= static_cast<ca::byte>(expected[i] ^ tag[i]);
	if (ca::tls::impl::disclosed(different) != 0U)
		return false;
	this->_run(nonce, text);
	return true;
}
