#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/disclosed.hpp"
#include "5-collections/tls/impl/key_schedule.hpp"


namespace {

	constexpr ca::usz BLOCK = 64U;
	constexpr ca::usz MAX_LABEL = 2U + 1U + 6U + 12U + 1U + ca::tls::impl::SECRET_SIZE + 1U;

} // namespace


[[nodiscard]] auto ca::tls::impl::hmac(const ca::tls::crypto& crypto, const ca::span<const ca::byte> key, const ca::span<const ca::byte> message) noexcept -> ca::tls::impl::secret {

	ca::byte pad[BLOCK] = {};
	ca::copy_bytes(pad, key.data(), key.size());
	for (ca::byte& b : pad)
		b = static_cast<ca::byte>(b ^ 0x36U);
	ca::tls::sha256_state state;
	ca::tls::impl::secret digest;
	crypto.sha256_begin(state);
	crypto.sha256_add(state, pad);
	crypto.sha256_add(state, message);
	crypto.sha256_end(state, digest._bytes);
	for (ca::byte& b : pad)
		b = static_cast<ca::byte>(b ^ 0x36U ^ 0x5CU);
	crypto.sha256_begin(state);
	crypto.sha256_add(state, pad);
	crypto.sha256_add(state, digest._bytes);
	crypto.sha256_end(state, digest._bytes);
	ca::wipe_bytes(pad, sizeof(pad));
	ca::wipe_bytes(&state, sizeof(state));
	return digest;
}

auto ca::tls::impl::expand_label(const ca::tls::crypto& crypto, const ca::tls::impl::secret& secret, const ca::sv::str label, const ca::span<const ca::byte> context, const ca::span<ca::byte> out) noexcept -> void {

	ca::byte info[MAX_LABEL];
	info[0] = 0U;
	info[1] = static_cast<ca::byte>(out.size());
	info[2] = static_cast<ca::byte>(6U + label.size());
	ca::copy_bytes(info + 3U, "tls13 ", 6U);
	ca::copy_bytes(info + 9U, label.data(), label.size());
	ca::usz size = 9U + label.size();
	info[size++] = static_cast<ca::byte>(context.size());
	ca::copy_bytes(info + size, context.data(), context.size());
	size += context.size();
	info[size++] = 1U;
	ca::tls::impl::secret block = ca::tls::impl::hmac(crypto, secret._bytes, ca::span<const ca::byte>{info, size});
	ca::copy_bytes(out.data(), block._bytes, out.size());
	ca::wipe_bytes(&block, sizeof(block));
}

[[nodiscard]] auto ca::tls::impl::derive_secret(const ca::tls::crypto& crypto, const ca::tls::impl::secret& secret, const ca::sv::str label, const ca::tls::impl::secret& hash) noexcept -> ca::tls::impl::secret {

	ca::tls::impl::secret derived;
	ca::tls::impl::expand_label(crypto, secret, label, hash._bytes, derived._bytes);
	return derived;
}

[[nodiscard]] auto ca::tls::impl::handshake_secret(const ca::tls::crypto& crypto, const ca::tls::impl::secret& shared) noexcept -> ca::tls::impl::secret {

	const ca::byte zeros[ca::tls::impl::SECRET_SIZE] = {};
	const ca::tls::impl::secret early = ca::tls::impl::hmac(crypto, zeros, zeros);
	const ca::tls::impl::secret salt = ca::tls::impl::derive_secret(crypto, early, "derived", ca::tls::impl::empty_hash(crypto));
	return ca::tls::impl::hmac(crypto, salt._bytes, shared._bytes);
}

[[nodiscard]] auto ca::tls::impl::master_secret(const ca::tls::crypto& crypto, const ca::tls::impl::secret& handshake) noexcept -> ca::tls::impl::secret {

	const ca::byte zeros[ca::tls::impl::SECRET_SIZE] = {};
	const ca::tls::impl::secret salt = ca::tls::impl::derive_secret(crypto, handshake, "derived", ca::tls::impl::empty_hash(crypto));
	return ca::tls::impl::hmac(crypto, salt._bytes, zeros);
}

[[nodiscard]] auto ca::tls::impl::empty_hash(const ca::tls::crypto& crypto) noexcept -> ca::tls::impl::secret {

	ca::tls::sha256_state state;
	ca::tls::impl::secret digest;
	crypto.sha256_begin(state);
	crypto.sha256_end(state, digest._bytes);
	return digest;
}

[[nodiscard]] auto ca::tls::impl::same_secret(const ca::tls::impl::secret& a, const ca::span<const ca::byte> b) noexcept -> bool {

	if (b.size() != ca::tls::impl::SECRET_SIZE)
		return false;
	volatile ca::u8 difference = 0U;
	for (ca::usz i = 0U; i < ca::tls::impl::SECRET_SIZE; ++i)
		difference = static_cast<ca::u8>(difference | (a._bytes[i] ^ b.data()[i]));
	return ca::tls::impl::disclosed<ca::u8>(difference) == 0U;
}
