#include "1-primitives/memory/wipe_bytes.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/random/getentropy.hpp"
#include "5-collections/tls/alert.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/tls/impl/alert_codes.hpp"
#include "5-collections/tls/impl/byte_reader.hpp"
#include "5-collections/tls/impl/byte_writer.hpp"
#include "5-collections/tls/impl/client_handshake.hpp"
#include "5-collections/tls/impl/handshake_message.hpp"
#include "5-collections/tls/impl/key_schedule.hpp"
#include "5-collections/tls/impl/server_name.hpp"
#include "5-collections/tls/signature_scheme.hpp"


namespace {

	constexpr ca::u32 SERVER_NAME = 0U;
	constexpr ca::u32 SUPPORTED_GROUPS = 10U;
	constexpr ca::u32 SIGNATURE_ALGORITHMS = 13U;
	constexpr ca::u32 APPLICATION_PROTOCOLS = 16U;
	constexpr ca::u32 SUPPORTED_VERSIONS = 43U;
	constexpr ca::u32 COOKIE = 44U;
	constexpr ca::u32 KEY_SHARE = 51U;
	constexpr ca::usz MAX_CHAIN = 16U;

	/* What a server may sign the handshake with; then what only certificates may be signed with. */
	constexpr ca::u32 SCHEMES[] = {
		static_cast<ca::u32>(ca::tls::signature_scheme::ecdsa_secp256r1_sha256),
		static_cast<ca::u32>(ca::tls::signature_scheme::ecdsa_secp384r1_sha384),
		static_cast<ca::u32>(ca::tls::signature_scheme::ed25519),
		static_cast<ca::u32>(ca::tls::signature_scheme::rsa_pss_rsae_sha256),
	};
	constexpr ca::u32 CERTIFICATE_SCHEMES[] = {0x0401U, 0x0501U, 0x0601U};

	[[nodiscard]] auto refused(const ca::tls::alert alert) noexcept -> ca::failure<ca::error> {
		return ca::failure{ca::tls::impl::alert_error(alert)};
	}

	[[nodiscard]] constexpr auto is_known(const ca::tls::cipher cipher) noexcept -> bool {
		return cipher == ca::tls::cipher::aes_128_gcm || cipher == ca::tls::cipher::chacha20_poly1305;
	}

} // namespace


// -- LIFECYCLE --------------------------------------------------------------

ca::tls::impl::client_handshake::client_handshake(const ca::tls::trust& trust, const ca::sv::str name, const ca::borrowed_slice<const ca::sv::str> protocols) noexcept
: _trust{trust}, _name{name}, _offered{protocols}, _protocol{}, _transcript{}, _handshake{}, _client{}, _server{}, _client_traffic{}, _server_traffic{}, _random{}, _session{}, _share{}, _own_key{nullptr}, _server_key{nullptr}, _cipher{ca::tls::cipher::aes_128_gcm}, _group{ca::tls::group::x25519}, _state{state::start}, _asked{false} {
	_transcript.begin(_trust.crypto());
}

auto ca::tls::impl::client_handshake::wipe(void) noexcept -> void {

	if (_own_key != nullptr)
		_trust.crypto().free_key(ca::exchange(_own_key, nullptr));
	if (_server_key != nullptr)
		_trust.crypto().free_key(ca::exchange(_server_key, nullptr));
	_transcript.wipe();
	ca::wipe_bytes(&_handshake, sizeof(_handshake));
	ca::wipe_bytes(&_client, sizeof(_client));
	ca::wipe_bytes(&_server, sizeof(_server));
	ca::wipe_bytes(&_client_traffic, sizeof(_client_traffic));
	ca::wipe_bytes(&_server_traffic, sizeof(_server_traffic));
}


// -- HELLOS -----------------------------------------------------------------

[[nodiscard]] auto ca::tls::impl::client_handshake::write_hello(ca::byte* const out) noexcept -> ca::result<ca::usz> {

	if (_state != state::start || !ca::sys::getentropy(_random) || !ca::sys::getentropy(_session)) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	const auto size = this->_put_hello(out, ca::span<const ca::byte>{});
	if (size)
		_state = state::hello;
	return size;
}

/* A ClientHello, with a new share of _group unless there is one. A session is named though there is none: what stands
   between lets TLS 1.3 through when it looks like TLS 1.2 resumed (RFC 8446 D.4). */
[[nodiscard]] auto ca::tls::impl::client_handshake::_put_hello(ca::byte* const out, const ca::span<const ca::byte> cookie) noexcept -> ca::result<ca::usz> {

	const ca::tls::crypto& crypto = _trust.crypto();
	const ca::span<ca::byte> own{_share, ca::tls::impl::share_size(_group)};
	if (_own_key == nullptr) {
		const auto offered = crypto.offer(_group, own);
		if (!offered) [[unlikely]]
			return refused(ca::tls::alert::internal_error);
		_own_key = *offered;
	}

	ca::tls::impl::byte_writer writer{out};
	writer.number(ca::tls::impl::CLIENT_HELLO, 1U);
	const ca::usz whole = writer.open(3U);
	writer.number(0x0303U, 2U);
	writer.bytes(_random);
	writer.number(sizeof(_session), 1U);
	writer.bytes(_session);
	writer.number(4U, 2U);
	writer.number(static_cast<ca::u32>(ca::tls::cipher::aes_128_gcm), 2U);
	writer.number(static_cast<ca::u32>(ca::tls::cipher::chacha20_poly1305), 2U);
	writer.number(1U, 1U);
	writer.number(0U, 1U);
	const ca::usz extensions = writer.open(2U);

	if (!ca::tls::impl::is_address(_name)) {
		writer.number(SERVER_NAME, 2U);
		const ca::usz extension = writer.open(2U);
		const ca::usz list = writer.open(2U);
		writer.number(0U, 1U);
		writer.number(static_cast<ca::u32>(_name.size()), 2U);
		writer.bytes(_name);
		writer.close(list, 2U);
		writer.close(extension, 2U);
	}

	writer.number(SUPPORTED_VERSIONS, 2U);
	writer.number(3U, 2U);
	writer.number(2U, 1U);
	writer.number(0x0304U, 2U);

	writer.number(SUPPORTED_GROUPS, 2U);
	writer.number(6U, 2U);
	writer.number(4U, 2U);
	writer.number(static_cast<ca::u32>(ca::tls::group::x25519), 2U);
	writer.number(static_cast<ca::u32>(ca::tls::group::secp256r1), 2U);

	writer.number(SIGNATURE_ALGORITHMS, 2U);
	const ca::usz algorithms = writer.open(2U);
	const ca::usz schemes = writer.open(2U);
	for (const ca::u32 scheme : SCHEMES)
		writer.number(scheme, 2U);
	for (const ca::u32 scheme : CERTIFICATE_SCHEMES)
		writer.number(scheme, 2U);
	writer.close(schemes, 2U);
	writer.close(algorithms, 2U);

	if (!_offered.empty()) {
		writer.number(APPLICATION_PROTOCOLS, 2U);
		const ca::usz extension = writer.open(2U);
		const ca::usz list = writer.open(2U);
		for (const ca::sv::str& protocol : _offered) {
			writer.number(static_cast<ca::u32>(protocol.size()), 1U);
			writer.bytes(protocol);
		}
		writer.close(list, 2U);
		writer.close(extension, 2U);
	}

	if (!cookie.empty()) {
		writer.number(COOKIE, 2U);
		writer.number(static_cast<ca::u32>(cookie.size() + 2U), 2U);
		writer.number(static_cast<ca::u32>(cookie.size()), 2U);
		writer.bytes(cookie);
	}

	writer.number(KEY_SHARE, 2U);
	const ca::usz extension = writer.open(2U);
	const ca::usz shares = writer.open(2U);
	writer.number(static_cast<ca::u32>(_group), 2U);
	writer.number(static_cast<ca::u32>(own.size()), 2U);
	writer.bytes(own);
	writer.close(shares, 2U);
	writer.close(extension, 2U);

	writer.close(extensions, 2U);
	writer.close(whole, 3U);
	_transcript.add(crypto, writer.written());
	return writer.written().size();
}

[[nodiscard]] auto ca::tls::impl::client_handshake::receive_hello(const ca::span<const ca::byte> message, ca::byte* const out) noexcept -> ca::result<ca::usz> {

	if (_state != state::hello && _state != state::second_hello)
		return refused(ca::tls::alert::unexpected_message);
	const auto body = ca::tls::impl::message_body(message, ca::tls::impl::SERVER_HELLO);
	if (!body)
		return body.propagate();
	const auto hello = ca::tls::impl::read_server_hello(*body);
	if (!hello)
		return hello.propagate();
	const ca::tls::cipher cipher = static_cast<ca::tls::cipher>(hello->_cipher);
	const bool same_session = ca::borrowed_slice<const ca::byte>{hello->_session} == ca::borrowed_slice<const ca::byte>{_session};
	if (!same_session || !is_known(cipher) || (_state == state::second_hello && cipher != _cipher))
		return refused(ca::tls::alert::illegal_parameter);
	_cipher = cipher;
	if (hello->_is_retry)
		return this->_retry(*hello, message, out);

	if (hello->_group == 0U)
		return refused(ca::tls::alert::missing_extension);
	if (hello->_group != static_cast<ca::u32>(_group) || hello->_share.size() != ca::tls::impl::share_size(_group))
		return refused(ca::tls::alert::illegal_parameter);
	const ca::tls::crypto& crypto = _trust.crypto();
	ca::tls::impl::secret shared;
	const auto agreed = crypto.complete(_own_key, _group, hello->_share, shared._bytes);
	crypto.free_key(ca::exchange(_own_key, nullptr));
	if (!agreed)
		return refused(ca::tls::alert::illegal_parameter);
	_transcript.add(crypto, message);
	const ca::tls::impl::secret hash = _transcript.hash(crypto);
	_handshake = ca::tls::impl::handshake_secret(crypto, shared);
	   _client = ca::tls::impl::derive_secret(crypto, _handshake, "c hs traffic", hash);
	   _server = ca::tls::impl::derive_secret(crypto, _handshake, "s hs traffic", hash);
	ca::wipe_bytes(&shared, sizeof(shared));
	_state = state::extensions;
	return 0U;
}

/* Says hello again as asked: once, and only when that changes the hello. */
[[nodiscard]] auto ca::tls::impl::client_handshake::_retry(const ca::tls::impl::server_hello& hello, const ca::span<const ca::byte> message, ca::byte* const out) noexcept -> ca::result<ca::usz> {

	if (_state == state::second_hello)
		return refused(ca::tls::alert::unexpected_message);
	if (hello._group == 0U && hello._cookie.empty())
		return refused(ca::tls::alert::illegal_parameter);
	if (hello._group != 0U && hello._group != static_cast<ca::u32>(ca::tls::group::secp256r1))
		return refused(ca::tls::alert::illegal_parameter);
	if (hello._cookie.size() > MAX_COOKIE)
		return refused(ca::tls::alert::handshake_failure);
	if (hello._group != 0U) {
		_group = ca::tls::group::secp256r1;
		_trust.crypto().free_key(ca::exchange(_own_key, nullptr));
	}
	_transcript.restart(_trust.crypto());
	_transcript.add(_trust.crypto(), message);
	_state = state::second_hello;
	return this->_put_hello(out, hello._cookie);
}


// -- MESSAGES ---------------------------------------------------------------

[[nodiscard]] auto ca::tls::impl::client_handshake::receive(const ca::span<const ca::byte> message) noexcept -> ca::result<void> {

	const ca::tls::crypto& crypto = _trust.crypto();
	const ca::u32 type = message[0U];
	const auto body = ca::tls::impl::message_body(message, type);
	if (!body)
		return body.propagate();
	ca::result<void> done{};
	if (_state == state::extensions && type == ca::tls::impl::ENCRYPTED_EXTENSIONS) {
		  done = this->_read_extensions(*body);
		_state = state::request_or_certificate;
	}
	else if (_state == state::request_or_certificate && type == ca::tls::impl::CERTIFICATE_REQUEST) {
		if (body->empty() || (*body)[0U] != 0U)
			return refused(ca::tls::alert::illegal_parameter);
		_asked = true;
		_state = state::certificate;
	}
	else if ((_state == state::request_or_certificate || _state == state::certificate) && type == ca::tls::impl::CERTIFICATE) {
		  done = this->_judge(*body);
		_state = state::verify;
	}
	else if (_state == state::verify && type == ca::tls::impl::CERTIFICATE_VERIFY) {
		  done = this->_check_signature(*body);
		_state = state::finished;
	}
	else if (_state == state::finished && type == ca::tls::impl::FINISHED) {
		if (!ca::tls::impl::same_secret(_transcript.finished_mac(crypto, _server), *body))
			return refused(ca::tls::alert::decrypt_error);
		_state = state::flight;
	}
	else
		return refused(ca::tls::alert::unexpected_message);
	if (!done)
		return done;
	_transcript.add(crypto, message);
	if (_state != state::flight)
		return done;

	ca::tls::impl::secret master = ca::tls::impl::master_secret(crypto, _handshake);
	const ca::tls::impl::secret all = _transcript.hash(crypto);
	_client_traffic = ca::tls::impl::derive_secret(crypto, master, "c ap traffic", all);
	_server_traffic = ca::tls::impl::derive_secret(crypto, master, "s ap traffic", all);
	ca::wipe_bytes(&master, sizeof(master));
	return done;
}

/* A server that asks for a certificate is told there is none; it may go on without. */
[[nodiscard]] auto ca::tls::impl::client_handshake::write_flight(ca::byte* const out) noexcept -> ca::usz {

	const ca::tls::crypto& crypto = _trust.crypto();
	ca::tls::impl::byte_writer writer{out};
	if (_asked) {
		writer.number(ca::tls::impl::CERTIFICATE, 1U);
		writer.number(4U, 3U);
		writer.number(0U, 4U);
		_transcript.add(crypto, writer.written());
	}
	const ca::tls::impl::secret mac = _transcript.finished_mac(crypto, _client);
	writer.number(ca::tls::impl::FINISHED, 1U);
	writer.number(sizeof(mac._bytes), 3U);
	writer.bytes(mac._bytes);
	_state = state::done;
	return writer.written().size();
}


// -- READING ----------------------------------------------------------------

/* Only answers to what the hello asked have a place here. */
[[nodiscard]] auto ca::tls::impl::client_handshake::_read_extensions(const ca::span<const ca::byte> body) noexcept -> ca::result<void> {

	ca::tls::impl::byte_reader reader{body};
	ca::tls::impl::byte_reader list{reader.vector(2U)};
	if (!reader.is_whole() || !reader.empty())
		return refused(ca::tls::alert::decode_error);
	bool named = false;
	bool grouped = false;
	bool spoken = false;
	while (!list.empty()) {
		const ca::u32 type = list.number(2U);
		const ca::span<const ca::byte> content = list.vector(2U);
		if (!list.is_whole())
			return refused(ca::tls::alert::decode_error);
		if (type != SERVER_NAME && type != SUPPORTED_GROUPS && type != APPLICATION_PROTOCOLS)
			return refused(ca::tls::alert::unsupported_extension);
		bool& seen = type == SERVER_NAME ? named : type == SUPPORTED_GROUPS ? grouped : spoken;
		if (seen)
			return refused(ca::tls::alert::illegal_parameter);
		seen = true;
		if (type != APPLICATION_PROTOCOLS)
			continue;
		const auto taken = this->_take_protocol(content);
		if (!taken)
			return taken;
	}
	return ca::result<void>{};
}

[[nodiscard]] auto ca::tls::impl::client_handshake::_take_protocol(const ca::span<const ca::byte> list) noexcept -> ca::result<void> {

	if (_offered.empty())
		return refused(ca::tls::alert::unsupported_extension);
	ca::tls::impl::byte_reader reader{list};
	ca::tls::impl::byte_reader names{reader.vector(2U)};
	const ca::span<const ca::byte> name = names.vector(1U);
	if (!reader.is_whole() || !reader.empty() || !names.is_whole() || !names.empty() || name.empty())
		return refused(ca::tls::alert::decode_error);
	for (const ca::sv::str& offered : _offered)
		if (ca::sv::str{reinterpret_cast<const char*>(name.data()), name.size()} == offered) {
			_protocol = offered;
			return ca::result<void>{};
		}
	return refused(ca::tls::alert::illegal_parameter);
}

/* Reads the certificates, and has them checked against the name and the roots. */
[[nodiscard]] auto ca::tls::impl::client_handshake::_judge(const ca::span<const ca::byte> body) noexcept -> ca::result<void> {

	ca::tls::impl::byte_reader reader{body};
	const ca::span<const ca::byte> context = reader.vector(1U);
	ca::tls::impl::byte_reader list{reader.vector(3U)};
	if (!reader.is_whole() || !reader.empty() || list.empty())
		return refused(ca::tls::alert::decode_error);
	if (!context.empty())
		return refused(ca::tls::alert::illegal_parameter);
	ca::span<const ca::byte> chain[MAX_CHAIN]{};
	ca::usz count = 0U;
	while (!list.empty()) {
		if (count == MAX_CHAIN)
			return refused(ca::tls::alert::bad_certificate);
		chain[count] = list.vector(3U);
		(void)list.vector(2U);
		if (!list.is_whole() || chain[count].empty())
			return refused(ca::tls::alert::decode_error);
		++count;
	}
	const auto key = _trust.crypto().verify_chain(_trust.roots(), ca::borrowed_slice<const ca::span<const ca::byte>>{chain, count}, _name);
	if (!key)
		return refused(key.error());
	_server_key = *key;
	return ca::result<void>{};
}

[[nodiscard]] auto ca::tls::impl::client_handshake::_check_signature(const ca::span<const ca::byte> body) noexcept -> ca::result<void> {

	ca::tls::impl::byte_reader reader{body};
	const ca::u32 code = reader.number(2U);
	const ca::span<const ca::byte> signature = reader.vector(2U);
	if (!reader.is_whole() || !reader.empty())
		return refused(ca::tls::alert::decode_error);
	bool offered = false;
	for (const ca::u32 scheme : SCHEMES)
		offered = offered || scheme == code;
	if (!offered)
		return refused(ca::tls::alert::illegal_parameter);
	const ca::tls::crypto& crypto = _trust.crypto();
	ca::byte content[ca::tls::impl::SIGNED_SIZE];
	ca::tls::impl::write_signed_content(_transcript.hash(crypto), content);
	const auto verified = crypto.verify(_server_key, static_cast<ca::tls::signature_scheme>(code), content, signature);
	crypto.free_key(ca::exchange(_server_key, nullptr));
	return verified ? ca::result<void>{} : ca::result<void>{refused(ca::tls::alert::decrypt_error)};
}
