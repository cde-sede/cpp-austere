#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/key_schedule.hpp"
#include "5-collections/tls/impl/record_keys.hpp"


ca::tls::impl::record_keys::record_keys(void) noexcept
: _state{}, _secret{}, _count{0U}, _nonce{}, _cipher{ca::tls::cipher::aes_128_gcm}, _set{false} {
}

[[nodiscard]] auto ca::tls::impl::record_keys::set(const ca::tls::crypto& crypto, const ca::tls::cipher cipher, const ca::tls::impl::secret& secret) noexcept -> ca::result<void> {

	const ca::tls::impl::secret from = secret;
	this->wipe(crypto);
	_secret = from;
	_cipher = cipher;
	 _count = 0U;
	ca::byte key[32];
	const ca::span<ca::byte> sized{key, cipher == ca::tls::cipher::aes_128_gcm ? 16U : 32U};
	ca::tls::impl::expand_label(crypto, _secret, "key", ca::span<const ca::byte>{}, sized);
	ca::tls::impl::expand_label(crypto, _secret, "iv", ca::span<const ca::byte>{}, _nonce);
	const auto begun = crypto.aead_begin(_state, cipher, sized);
	_set = begun.ok();
	ca::wipe_bytes(key, sizeof(key));
	return begun;
}

[[nodiscard]] auto ca::tls::impl::record_keys::update(const ca::tls::crypto& crypto) noexcept -> ca::result<void> {

	ca::tls::impl::secret next;
	ca::tls::impl::expand_label(crypto, _secret, "traffic upd", ca::span<const ca::byte>{}, next._bytes);
	return this->set(crypto, _cipher, next);
}

/* The nonce of the next record, which is counted. */
auto ca::tls::impl::record_keys::_next_nonce(ca::byte (&nonce)[12]) noexcept -> void {

	ca::copy_bytes(nonce, _nonce, sizeof(_nonce));
	for (ca::usz i = 0U; i < 8U; ++i)
		nonce[11U - i] = static_cast<ca::byte>(nonce[11U - i] ^ static_cast<ca::byte>(_count >> 8U * i));
	++_count;
}

[[nodiscard]] auto ca::tls::impl::record_keys::seal(const ca::tls::crypto& crypto, const ca::span<const ca::byte> header, const ca::span<ca::byte> text, const ca::span<ca::byte> tag) noexcept -> ca::result<void> {

	ca::byte nonce[12];
	this->_next_nonce(nonce);
	return crypto.seal(_state, nonce, header, text, tag);
}

[[nodiscard]] auto ca::tls::impl::record_keys::open(const ca::tls::crypto& crypto, const ca::span<const ca::byte> header, const ca::span<ca::byte> text, const ca::span<const ca::byte> tag) noexcept -> ca::result<void> {

	ca::byte nonce[12];
	this->_next_nonce(nonce);
	const auto opened = crypto.open(_state, nonce, header, text, tag);
	if (!opened)
		--_count;
	return opened;
}

auto ca::tls::impl::record_keys::wipe(const ca::tls::crypto& crypto) noexcept -> void {

	if (_set)
		crypto.aead_end(_state);
	_set = false;
	ca::wipe_bytes(&_secret, sizeof(_secret));
	ca::wipe_bytes(_nonce, sizeof(_nonce));
}
