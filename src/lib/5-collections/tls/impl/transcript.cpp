#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/handshake_message.hpp"
#include "5-collections/tls/impl/key_schedule.hpp"
#include "5-collections/tls/impl/transcript.hpp"


auto ca::tls::impl::transcript::begin(const ca::tls::crypto& crypto) noexcept -> void {
	crypto.sha256_begin(_state);
}

auto ca::tls::impl::transcript::add(const ca::tls::crypto& crypto, const ca::span<const ca::byte> message) noexcept -> void {
	crypto.sha256_add(_state, message);
}

auto ca::tls::impl::transcript::restart(const ca::tls::crypto& crypto) noexcept -> void {

	const ca::tls::impl::secret first = this->hash(crypto);
	const ca::byte header[4] = {ca::tls::impl::MESSAGE_HASH, 0U, 0U, sizeof(first._bytes)};
	this->begin(crypto);
	this->add(crypto, header);
	this->add(crypto, first._bytes);
}

[[nodiscard]] auto ca::tls::impl::transcript::hash(const ca::tls::crypto& crypto) const noexcept -> ca::tls::impl::secret {

	ca::tls::sha256_state state = _state;
	ca::tls::impl::secret digest;
	crypto.sha256_end(state, digest._bytes);
	return digest;
}

[[nodiscard]] auto ca::tls::impl::transcript::finished_mac(const ca::tls::crypto& crypto, const ca::tls::impl::secret& secret) const noexcept -> ca::tls::impl::secret {

	ca::tls::impl::secret key;
	ca::tls::impl::expand_label(crypto, secret, "finished", ca::span<const ca::byte>{}, key._bytes);
	const ca::tls::impl::secret hash = this->hash(crypto);
	return ca::tls::impl::hmac(crypto, key._bytes, hash._bytes);
}

auto ca::tls::impl::transcript::wipe(void) noexcept -> void {
	ca::wipe_bytes(&_state, sizeof(_state));
}
