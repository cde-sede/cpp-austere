#include "1-primitives/memory/wipe_bytes.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/random/getentropy.hpp"
#include "5-collections/tls/alert.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/tls/impl/alert_codes.hpp"
#include "5-collections/tls/impl/byte_reader.hpp"
#include "5-collections/tls/impl/byte_writer.hpp"
#include "5-collections/tls/impl/handshake_message.hpp"
#include "5-collections/tls/impl/key_schedule.hpp"
#include "5-collections/tls/impl/server_handshake.hpp"
#include "5-collections/tls/signature_scheme.hpp"


namespace {

	constexpr ca::usz MAX_SIGNATURE = 512U;

	[[nodiscard]] auto refused(const ca::tls::alert alert) noexcept -> ca::failure<ca::error> {
		return ca::failure{ca::tls::impl::alert_error(alert)};
	}

	/* A ServerHello up to its key_share extension, whose content is the caller's. */
	auto put_hello(ca::tls::impl::byte_writer& writer, const ca::span<const ca::byte> random, const ca::span<const ca::byte> session, const ca::tls::cipher cipher, const ca::usz share) noexcept -> void {

		writer.number(ca::tls::impl::SERVER_HELLO, 1U);
		writer.number(static_cast<ca::u32>(2U + 32U + 1U + session.size() + 2U + 1U + 2U + 6U + 4U + share), 3U);
		writer.number(0x0303U, 2U);
		writer.bytes(random);
		writer.number(static_cast<ca::u32>(session.size()), 1U);
		writer.bytes(session);
		writer.number(static_cast<ca::u32>(cipher), 2U);
		writer.number(0U, 1U);
		writer.number(static_cast<ca::u32>(6U + 4U + share), 2U);
		writer.number(43U, 2U);
		writer.number(2U, 2U);
		writer.number(0x0304U, 2U);
		writer.number(51U, 2U);
		writer.number(static_cast<ca::u32>(share), 2U);
	}

} // namespace


// -- LIFECYCLE --------------------------------------------------------------

ca::tls::impl::server_handshake::server_handshake(const ca::tls::identity& identity, const ca::borrowed_slice<const ca::sv::str> protocols) noexcept
: _identity{identity}, _offered{protocols}, _protocol{}, _transcript{}, _handshake{}, _client{}, _server{}, _client_traffic{}, _server_traffic{}, _cipher{ca::tls::cipher::aes_128_gcm}, _group{ca::tls::group::x25519}, _state{state::hello}, _early_data{false} {
	_transcript.begin(_identity.crypto());
}

auto ca::tls::impl::server_handshake::wipe(void) noexcept -> void {

	_transcript.wipe();
	ca::wipe_bytes(&_handshake, sizeof(_handshake));
	ca::wipe_bytes(&_client, sizeof(_client));
	ca::wipe_bytes(&_server, sizeof(_server));
	ca::wipe_bytes(&_client_traffic, sizeof(_client_traffic));
	ca::wipe_bytes(&_server_traffic, sizeof(_server_traffic));
}


// -- MESSAGES ---------------------------------------------------------------

[[nodiscard]] auto ca::tls::impl::server_handshake::receive_hello(const ca::span<const ca::byte> message, ca::byte* const out) noexcept -> ca::result<ca::usz> {

	if (_state != state::hello && _state != state::second_hello)
		return refused(ca::tls::alert::unexpected_message);
	const auto body = ca::tls::impl::message_body(message, ca::tls::impl::CLIENT_HELLO);
	if (!body)
		return body.propagate();
	const auto hello = ca::tls::impl::read_client_hello(*body);
	if (!hello)
		return hello.propagate();
	const auto ciphered = this->_choose_cipher(*hello);
	if (!ciphered)
		return ciphered.propagate();
	const auto spoken = this->_choose_protocol(*hello);
	if (!spoken)
		return spoken.propagate();
	if (!ca::tls::impl::lists(hello->_schemes, static_cast<ca::u32>(_identity.key()._scheme)))
		return refused(ca::tls::alert::handshake_failure);
	const auto peer = this->_choose_share(*hello);
	if (!peer)
		return peer.propagate();
	_early_data = hello->_early_data;
	if (peer->empty())
		return this->_retry(*hello, message, out);

	ca::byte random[32];
	ca::byte share[ca::tls::impl::MAX_SHARE];
	ca::tls::impl::secret shared;
	const ca::span<const ca::byte> own{share, ca::tls::impl::share_size(_group)};
	if (!ca::sys::getentropy(random)) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	if (!_identity.crypto().agree(_group, *peer, ca::span<ca::byte>{share, own.size()}, shared._bytes))
		return refused(ca::tls::alert::illegal_parameter);
	ca::tls::impl::byte_writer writer{out};
	put_hello(writer, random, hello->_session, _cipher, 4U + own.size());
	writer.number(static_cast<ca::u32>(_group), 2U);
	writer.number(static_cast<ca::u32>(own.size()), 2U);
	writer.bytes(own);
	_transcript.add(_identity.crypto(), message);
	_transcript.add(_identity.crypto(), writer.written());
	this->_derive_handshake(shared);
	ca::wipe_bytes(&shared, sizeof(shared));
	_state = state::flight;
	return writer.written().size();
}

[[nodiscard]] auto ca::tls::impl::server_handshake::write_flight(const ca::span<ca::byte> out) noexcept -> ca::result<ca::usz> {

	if (_state != state::flight || out.size() < FLIGHT_ROOM + _identity.certificates().size()) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	const ca::tls::crypto& crypto = _identity.crypto();
	ca::tls::impl::byte_writer writer{out.data()};
	writer.number(ca::tls::impl::ENCRYPTED_EXTENSIONS, 1U);
	const ca::usz extensions = writer.open(3U);
	const ca::usz list = writer.open(2U);
	if (!_protocol.empty()) {
		const ca::u32 size = static_cast<ca::u32>(_protocol.size());
		writer.number(16U, 2U);
		writer.number(size + 3U, 2U);
		writer.number(size + 1U, 2U);
		writer.number(size, 1U);
		writer.bytes(_protocol);
	}
	writer.close(list, 2U);
	writer.close(extensions, 3U);
	writer.bytes(_identity.certificates());
	_transcript.add(_identity.crypto(), writer.written());

	ca::byte content[ca::tls::impl::SIGNED_SIZE];
	ca::tls::impl::write_signed_content(_transcript.hash(crypto), content);
	const ca::usz verify = writer.written().size();
	writer.number(ca::tls::impl::CERTIFICATE_VERIFY, 1U);
	const ca::usz whole = writer.open(3U);
	writer.number(static_cast<ca::u32>(_identity.key()._scheme), 2U);
	const ca::usz signature = writer.open(2U);
	const auto size = crypto.sign(_identity.key(), content, ca::span<ca::byte>{writer.end(), MAX_SIGNATURE});
	if (!size || *size > MAX_SIGNATURE) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	writer.skip(*size);
	writer.close(signature, 2U);
	writer.close(whole, 3U);
	_transcript.add(_identity.crypto(), writer.written().without_prefix(verify));

	const ca::usz finished = writer.written().size();
	const ca::tls::impl::secret mac = _transcript.finished_mac(_identity.crypto(), _server);
	writer.number(ca::tls::impl::FINISHED, 1U);
	writer.number(sizeof(mac._bytes), 3U);
	writer.bytes(mac._bytes);
	_transcript.add(_identity.crypto(), writer.written().without_prefix(finished));

	ca::tls::impl::secret master = ca::tls::impl::master_secret(crypto, _handshake);
	const ca::tls::impl::secret all = _transcript.hash(crypto);
	_client_traffic = ca::tls::impl::derive_secret(crypto, master, "c ap traffic", all);
	_server_traffic = ca::tls::impl::derive_secret(crypto, master, "s ap traffic", all);
	ca::wipe_bytes(&master, sizeof(master));
	_state = state::finished;
	return writer.written().size();
}

[[nodiscard]] auto ca::tls::impl::server_handshake::receive_finished(const ca::span<const ca::byte> message) noexcept -> ca::result<void> {

	if (_state != state::finished)
		return refused(ca::tls::alert::unexpected_message);
	const auto body = ca::tls::impl::message_body(message, ca::tls::impl::FINISHED);
	if (!body)
		return body.propagate();
	if (!ca::tls::impl::same_secret(_transcript.finished_mac(_identity.crypto(), _client), *body))
		return refused(ca::tls::alert::decrypt_error);
	_state = state::done;
	return ca::result<void>{};
}


// -- CHOOSING ---------------------------------------------------------------

/* The client's first cipher that is spoken here: it knows which one its hardware likes. */
[[nodiscard]] auto ca::tls::impl::server_handshake::_choose_cipher(const ca::tls::impl::client_hello& hello) noexcept -> ca::result<void> {

	ca::tls::impl::byte_reader reader{hello._ciphers};
	while (!reader.empty()) {
		const ca::tls::cipher cipher = static_cast<ca::tls::cipher>(reader.number(2U));
		if (cipher != ca::tls::cipher::aes_128_gcm && cipher != ca::tls::cipher::chacha20_poly1305)
			continue;
		if (_state == state::second_hello && cipher != _cipher)
			return refused(ca::tls::alert::illegal_parameter);
		_cipher = cipher;
		return ca::result<void>{};
	}
	return refused(ca::tls::alert::handshake_failure);
}

[[nodiscard]] auto ca::tls::impl::server_handshake::_choose_protocol(const ca::tls::impl::client_hello& hello) noexcept -> ca::result<void> {

	_protocol = ca::sv::str{};
	if (hello._protocols.empty() || _offered.empty())
		return ca::result<void>{};
	for (const ca::sv::str& offered : _offered) {
		ca::tls::impl::byte_reader reader{hello._protocols};
		while (!reader.empty()) {
			const ca::span<const ca::byte> name = reader.vector(1U);
			if (!reader.is_whole() || name.empty())
				return refused(ca::tls::alert::decode_error);
			if (_protocol.empty() && ca::sv::str{reinterpret_cast<const char*>(name.data()), name.size()} == offered)
				_protocol = offered;
		}
		if (!_protocol.empty())
			return ca::result<void>{};
	}
	return refused(ca::tls::alert::no_application_protocol);
}

/* The client's share of the group chosen; empty when it sent none for a group both know, and is to
   be asked for one. */
[[nodiscard]] auto ca::tls::impl::server_handshake::_choose_share(const ca::tls::impl::client_hello& hello) noexcept -> ca::result<ca::span<const ca::byte>> {

	ca::span<const ca::byte> chosen{};
	ca::tls::impl::byte_reader reader{hello._shares};
	while (!reader.empty()) {
		const ca::u32 code = reader.number(2U);
		const ca::span<const ca::byte> share = reader.vector(2U);
		if (!reader.is_whole())
			return refused(ca::tls::alert::decode_error);
		const ca::tls::group group = static_cast<ca::tls::group>(code);
		if (group != ca::tls::group::x25519 && group != ca::tls::group::secp256r1)
			continue;
		if (share.size() != ca::tls::impl::share_size(group) || !ca::tls::impl::lists(hello._groups, code))
			return refused(ca::tls::alert::illegal_parameter);
		if (_state == state::second_hello ? group != _group : !chosen.empty() && group != ca::tls::group::x25519)
			continue;
		_group = group;
		chosen = share;
	}
	if (!chosen.empty())
		return chosen;
	if (_state == state::second_hello)
		return refused(ca::tls::alert::illegal_parameter);
	if (ca::tls::impl::lists(hello._groups, static_cast<ca::u32>(ca::tls::group::x25519)))
		_group = ca::tls::group::x25519;
	else if (ca::tls::impl::lists(hello._groups, static_cast<ca::u32>(ca::tls::group::secp256r1)))
		_group = ca::tls::group::secp256r1;
	else
		return refused(ca::tls::alert::handshake_failure);
	return chosen;
}

/* Asks for a hello with a share of _group; the first one stays in the transcript as its hash. */
[[nodiscard]] auto ca::tls::impl::server_handshake::_retry(const ca::tls::impl::client_hello& hello, const ca::span<const ca::byte> message, ca::byte* const out) noexcept -> ca::usz {

	const ca::tls::crypto& crypto = _identity.crypto();
	_transcript.add(crypto, message);
	_transcript.restart(crypto);
	ca::tls::impl::byte_writer writer{out};
	put_hello(writer, ca::tls::impl::RETRY_RANDOM, hello._session, _cipher, 2U);
	writer.number(static_cast<ca::u32>(_group), 2U);
	_transcript.add(_identity.crypto(), writer.written());
	_state = state::second_hello;
	return writer.written().size();
}


// -- SECRETS ----------------------------------------------------------------

auto ca::tls::impl::server_handshake::_derive_handshake(const ca::tls::impl::secret& shared) noexcept -> void {

	const ca::tls::crypto& crypto = _identity.crypto();
	const ca::tls::impl::secret hash = _transcript.hash(crypto);
	_handshake = ca::tls::impl::handshake_secret(crypto, shared);
	   _client = ca::tls::impl::derive_secret(crypto, _handshake, "c hs traffic", hash);
	   _server = ca::tls::impl::derive_secret(crypto, _handshake, "s hs traffic", hash);
}
