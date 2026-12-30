#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/move_bytes.hpp"
#include "1-primitives/numeric/min.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/optional.hpp"
#include "5-collections/tls/alert_of.hpp"
#include "5-collections/tls/impl/alert_codes.hpp"
#include "5-collections/tls/impl/engine_core.hpp"
#include "5-collections/tls/impl/handshake_message.hpp"


namespace {

	constexpr ca::u8 CHANGE_CIPHER_SPEC = 20U;
	constexpr ca::u8 ALERT = 21U;
	constexpr ca::u8 HANDSHAKE = 22U;
	constexpr ca::u8 APPLICATION_DATA = 23U;
	constexpr ca::usz HEADER = 5U;
	constexpr ca::usz TAG = 16U;
	constexpr ca::usz MESSAGE_HEADER = 4U;

	/* Early data is refused by skipping what does not open, up to this much. */
	constexpr ca::usz MAX_SKIPPED = 65536U;

	/* Under the 2^24.5 records AES-GCM may protect with one key. */
	constexpr ca::u64 MAX_RECORDS = 1U << 23U;

	/* Less room than this is left to grow: small records cost more than waiting. */
	constexpr ca::usz MIN_ROOM = 1024U;

	[[nodiscard]] auto refused(const ca::tls::alert alert) noexcept -> ca::failure<ca::error> {
		return ca::failure{ca::tls::impl::alert_error(alert)};
	}

	auto put_header(ca::byte* const at, const ca::u8 type, const ca::usz size) noexcept -> void {

		at[0] = type;
		at[1] = 3U;
		at[2] = 3U;
		at[3] = static_cast<ca::byte>(size >> 8U);
		at[4] = static_cast<ca::byte>(size);
	}

} // namespace


// -- LIFECYCLE --------------------------------------------------------------

template <typename H>
ca::tls::impl::basic_engine_core<H>::basic_engine_core(void* const memory, const H& handshake) noexcept
: _crypto{handshake.crypto()}, _handshake{handshake}, _reads{}, _writes{}, _in{static_cast<ca::byte*>(memory)}, _out{static_cast<ca::byte*>(memory) + INPUT}, _text_at{0U}, _text_end{0U}, _raw_at{0U}, _raw_end{0U}, _out_at{0U}, _out_end{0U}, _skippable{0U}, _failure{}, _failed{false}, _established{false}, _peer_closed{false}, _input_ended{false}, _closed{false}, _owes_update{false}, _gathering{false}, _changed{false} {
}

template <typename H>
auto ca::tls::impl::basic_engine_core<H>::cleanup(void) noexcept -> void {

	_reads.wipe(_crypto);
	_writes.wipe(_crypto);
	_handshake.wipe();
}


/* What a client says first; a server waits for it. */
template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::start(void) noexcept -> ca::result<void> {

	if constexpr (H::IS_CLIENT) {
		const auto hello = _handshake.write_hello(_out + HEADER);
		if (!hello) [[unlikely]]
			return hello.propagate();
		this->_put_plain(HANDSHAKE, *hello);
	}
	return ca::result<void>{};
}


// -- INPUT ------------------------------------------------------------------

/* Everything held is moved to the front first. */
template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::input_window(void) noexcept -> ca::span<ca::byte> {

	if (_failed || this->input_ended())
		return ca::span<ca::byte>{};
	const ca::usz text = _text_end - _text_at;
	const ca::usz raw = _raw_end - _raw_at;
	if (_text_at != 0U)
		ca::move_bytes(_in, _in + _text_at, text);
	if (_raw_at != text)
		ca::move_bytes(_in + text, _in + _raw_at, raw);
	 _text_at = 0U;
	_text_end = text;
	  _raw_at = text;
	 _raw_end = text + raw;
	return ca::span<ca::byte>{_in + _raw_end, INPUT - _raw_end};
}

template <typename H>
auto ca::tls::impl::basic_engine_core<H>::received(const ca::usz count) noexcept -> void {
	_raw_end += count;
}

template <typename H>
auto ca::tls::impl::basic_engine_core<H>::receive_end(void) noexcept -> void {
	_input_ended = true;
}

template <typename H>
auto ca::tls::impl::basic_engine_core<H>::consume(const ca::usz count) noexcept -> void {
	_text_at += ca::min(count, this->plaintext().size());
}

/* Opens records until there is plaintext, or no whole record. */
template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::advance(void) noexcept -> ca::result<void> {

	if (_failed)
		return ca::failure{_failure};
	const auto done = this->_advance();
	if (!done)
		this->_fail(done.error());
	return done;
}

template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::_advance(void) noexcept -> ca::result<void> {

	while (!_peer_closed && this->plaintext().empty()) {
		const ca::usz held = _raw_end - _raw_at;
		if (held < HEADER)
			break;
		const ca::byte* const header = _in + _raw_at;
		const ca::u8 type = header[0];
		const ca::usz size = static_cast<ca::usz>(header[3]) << 8U | header[4];
		if (type < CHANGE_CIPHER_SPEC || type > APPLICATION_DATA || header[1] != 3U)
			return refused(ca::tls::alert::unexpected_message);
		if (size > MAX_TEXT + 256U || (_text_end - _text_at) + HEADER + size > INPUT)
			return refused(ca::tls::alert::record_overflow);
		if (held < HEADER + size)
			break;
		const auto opened = this->_open_record(type, size);
		if (!opened)
			return opened.propagate();
	}
	if (_owes_update && this->_room(RESERVE) >= RESERVE)
		return this->_put_update();
	return ca::result<void>{};
}

/* Opens the record at _raw_at, whole, and deals with what is in it. */
template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::_open_record(const ca::u8 type, const ca::usz size) noexcept -> ca::result<void> {

	ca::byte* const header = _in + _raw_at;
	ca::byte* const text = header + HEADER;
	_raw_at += HEADER + size;
	if (type == CHANGE_CIPHER_SPEC) {
		const bool allowed = !_established && !_gathering && size == 1U && text[0] == 1U;
		return allowed ? ca::result<void>{} : ca::result<void>{refused(ca::tls::alert::unexpected_message)};
	}

	ca::u8 kind = type;
	ca::usz length = size;
	if (_reads.is_set()) {
		if (type == ALERT && !_established && size == 2U)
			return this->_take_alert(ca::span<const ca::byte>{text, size});
		if (type != APPLICATION_DATA)
			return refused(ca::tls::alert::unexpected_message);
		const bool opened = size > TAG && _reads.open(_crypto, ca::span<const ca::byte>{header, HEADER}, ca::span<ca::byte>{text, size - TAG}, ca::span<const ca::byte>{text + size - TAG, TAG});
		if (!opened) {
			if (size > _skippable)
				return refused(ca::tls::alert::bad_record_mac);
			_skippable -= size;
			return ca::result<void>{};
		}
		_skippable = 0U;
		    length = size - TAG;
		while (length != 0U && text[length - 1U] == 0U)
			--length;
		if (length == 0U)
			return refused(ca::tls::alert::unexpected_message);
		kind = text[--length];
	}
	else if (type == APPLICATION_DATA) {
		if (size > _skippable)
			return refused(ca::tls::alert::unexpected_message);
		_skippable -= size;
		return ca::result<void>{};
	}
	if (length > MAX_TEXT)
		return refused(ca::tls::alert::record_overflow);

	if (_gathering && kind != HANDSHAKE)
		return refused(ca::tls::alert::unexpected_message);
	if (kind == ALERT)
		return this->_take_alert(ca::span<const ca::byte>{text, length});
	if (kind == APPLICATION_DATA) {
		if (!_established)
			return refused(ca::tls::alert::unexpected_message);
		 _text_at = static_cast<ca::usz>(text - _in);
		_text_end = _text_at + length;
		return ca::result<void>{};
	}
	if (kind != HANDSHAKE || length == 0U)
		return refused(ca::tls::alert::unexpected_message);
	if (!_gathering) {
		  _text_at = static_cast<ca::usz>(text - _in);
		 _text_end = _text_at;
		_gathering = true;
	}
	ca::move_bytes(_in + _text_end, text, length);
	_text_end += length;
	return this->_take_messages();
}

template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::_take_alert(const ca::span<const ca::byte> text) noexcept -> ca::result<void> {

	if (text.size() != 2U)
		return refused(ca::tls::alert::decode_error);
	const ca::tls::alert alert = static_cast<ca::tls::alert>(text[1U]);
	if (alert == ca::tls::alert::user_canceled)
		return ca::result<void>{};
	_peer_closed = true;
	return alert == ca::tls::alert::close_notify ? ca::result<void>{} : ca::result<void>{refused(alert)};
}


// -- HANDSHAKE --------------------------------------------------------------

/* Takes every whole message gathered. */
template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::_take_messages(void) noexcept -> ca::result<void> {

	while (_text_end - _text_at >= MESSAGE_HEADER) {
		const ca::byte* const header = _in + _text_at;
		const ca::usz size = MESSAGE_HEADER + (static_cast<ca::usz>(header[1]) << 16U | static_cast<ca::usz>(header[2]) << 8U | header[3]);
		if (size > MAX_TEXT)
			return refused(ca::tls::alert::illegal_parameter);
		if (_text_end - _text_at < size)
			break;
		_text_at += size;
		const auto taken = this->_take_message(ca::span<const ca::byte>{header, size});
		if (!taken)
			return taken.propagate();
		if (*taken && _text_at != _text_end)
			return refused(ca::tls::alert::unexpected_message);
	}
	_gathering = _text_at != _text_end;
	return ca::result<void>{};
}

/* Returns whether the message ends its record: one that changes keys does, as all a client sends. */
template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::_take_message(const ca::span<const ca::byte> message) noexcept -> ca::result<bool> {

	if (_established) {
		if (H::IS_CLIENT && message[0U] == ca::tls::impl::NEW_SESSION_TICKET)
			return false;
		if (message[0U] != ca::tls::impl::KEY_UPDATE)
			return refused(ca::tls::alert::unexpected_message);
		if (message.size() != MESSAGE_HEADER + 1U)
			return refused(ca::tls::alert::decode_error);
		if (message[MESSAGE_HEADER] > 1U)
			return refused(ca::tls::alert::illegal_parameter);
		_owes_update = _owes_update || message[MESSAGE_HEADER] == 1U;
		if (!_reads.update(_crypto)) [[unlikely]]
			return refused(ca::tls::alert::internal_error);
		return true;
	}
	if constexpr (H::IS_CLIENT) {
		if (!_handshake.has_keys())
			return this->_take_hello(message);
		const auto taken = _handshake.receive(message);
		if (!taken)
			return taken.propagate();
		if (!_handshake.owes_flight())
			return false;
		const auto ended = this->_end_handshake();
		if (!ended) [[unlikely]]
			return ended.propagate();
		return true;
	}
	else {
		if (!_handshake.has_keys()) {
			const auto answered = this->_answer_hello(message);
			if (!answered)
				return answered.propagate();
			return true;
		}
		const auto finished = _handshake.receive_finished(message);
		if (!finished)
			return finished.propagate();
		if (!_reads.set(_crypto, _handshake.cipher(), _handshake.client_traffic())) [[unlikely]]
			return refused(ca::tls::alert::internal_error);
		_handshake.wipe();
		_established = true;
		return true;
	}
}

/* The server's hello, or one that asks for another, said here then. */
template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::_take_hello(const ca::span<const ca::byte> message) noexcept -> ca::result<bool> requires H::IS_CLIENT {

	if (this->_room(HEADER + H::HELLO_ROOM) < HEADER + H::HELLO_ROOM) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	const auto again = _handshake.receive_hello(message, _out + _out_end + HEADER);
	if (!again)
		return again.propagate();
	if (*again != 0U) {
		this->_put_plain(HANDSHAKE, *again);
		return true;
	}
	if (!_reads.set(_crypto, _handshake.cipher(), _handshake.server()) || !_writes.set(_crypto, _handshake.cipher(), _handshake.client())) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	return true;
}

/* The client's last messages; what it says after is application data. */
template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::_end_handshake(void) noexcept -> ca::result<void> requires H::IS_CLIENT {

	constexpr ca::usz WHOLE = HEADER + 1U + HEADER + H::FLIGHT_ROOM + 1U + TAG;
	if (this->_room(WHOLE) < WHOLE) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	_out[_out_end + HEADER] = 1U;
	this->_put_plain(CHANGE_CIPHER_SPEC, 1U);
	const auto sealed = this->_put_sealed(HANDSHAKE, _handshake.write_flight(_out + _out_end + HEADER));
	if (!sealed) [[unlikely]]
		return sealed;
	if (!_reads.set(_crypto, _handshake.cipher(), _handshake.server_traffic()) || !_writes.set(_crypto, _handshake.cipher(), _handshake.client_traffic())) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	_handshake.wipe();
	_established = true;
	return ca::result<void>{};
}

template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::_answer_hello(const ca::span<const ca::byte> message) noexcept -> ca::result<void> requires (!H::IS_CLIENT) {

	if (this->_room(HEADER + H::HELLO_ROOM + HEADER + 1U) < HEADER + H::HELLO_ROOM + HEADER + 1U) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	const auto hello = _handshake.receive_hello(message, _out + _out_end + HEADER);
	if (!hello)
		return hello.propagate();
	this->_put_plain(HANDSHAKE, *hello);
	if (!_changed) {
		_out[_out_end + HEADER] = 1U;
		this->_put_plain(CHANGE_CIPHER_SPEC, 1U);
		_changed = true;
	}
	_skippable = _handshake.has_early_data() ? MAX_SKIPPED : 0U;
	if (!_handshake.has_keys())
		return ca::result<void>{};

	if (!_reads.set(_crypto, _handshake.cipher(), _handshake.client()) || !_writes.set(_crypto, _handshake.cipher(), _handshake.server())) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	const ca::usz room = ca::min(this->_room(OUTPUT), HEADER + MAX_TEXT + 1U + TAG);
	if (room < HEADER + 1U + TAG) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	const auto flight = _handshake.write_flight(ca::span<ca::byte>{_out + _out_end + HEADER, room - HEADER - 1U - TAG});
	if (!flight)
		return flight.propagate();
	const auto sealed = this->_put_sealed(HANDSHAKE, *flight);
	if (!sealed)
		return sealed.propagate();
	return _writes.set(_crypto, _handshake.cipher(), _handshake.server_traffic()) ? ca::result<void>{} : ca::result<void>{refused(ca::tls::alert::internal_error)};
}


// -- OUTPUT -----------------------------------------------------------------

/* What is left at the end of the output, brought to wanted when moving what it holds can. */
template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::_room(const ca::usz wanted) noexcept -> ca::usz {

	if (OUTPUT - _out_end < wanted && _out_at != 0U) {
		ca::move_bytes(_out, _out + _out_at, _out_end - _out_at);
		_out_end -= _out_at;
		 _out_at = 0U;
	}
	return OUTPUT - _out_end;
}

template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::send(const ca::span<const ca::byte> bytes) noexcept -> ca::usz {

	if (!_established || _closed || _failed)
		return 0U;
	constexpr ca::usz OVERHEAD = HEADER + 1U + TAG + RESERVE;
	ca::usz taken = 0U;
	while (taken != bytes.size()) {
		const ca::usz left = ca::min(bytes.size() - taken, MAX_TEXT);
		_owes_update = _owes_update || _writes.count() >= MAX_RECORDS;
		if (_owes_update && this->_room(RESERVE) >= RESERVE) {
			const auto updated = this->_put_update();
			if (!updated) [[unlikely]] {
				this->_fail(updated.error());
				break;
			}
		}
		const ca::usz room = this->_room(left + OVERHEAD);
		const ca::usz size = room > OVERHEAD ? ca::min(left, room - OVERHEAD) : 0U;
		if (size < ca::min(left, MIN_ROOM))
			break;
		ca::copy_bytes(_out + _out_end + HEADER, bytes.data() + taken, size);
		const auto sealed = this->_put_sealed(APPLICATION_DATA, size);
		if (!sealed) [[unlikely]] {
			this->_fail(sealed.error());
			break;
		}
		taken += size;
	}
	return taken;
}

template <typename H>
auto ca::tls::impl::basic_engine_core<H>::sent(const ca::usz count) noexcept -> void {

	_out_at += ca::min(count, _out_end - _out_at);
	if (_out_at != _out_end)
		return;
	 _out_at = 0U;
	_out_end = 0U;
}

template <typename H>
auto ca::tls::impl::basic_engine_core<H>::close(void) noexcept -> void {

	if (_closed || _failed)
		return;
	this->_put_alert(ca::tls::alert::close_notify);
	_closed = true;
}

/* Makes a record of the size bytes put HEADER after the end of the output. */
template <typename H>
auto ca::tls::impl::basic_engine_core<H>::_put_plain(const ca::u8 type, const ca::usz size) noexcept -> void {

	put_header(_out + _out_end, type, size);
	_out_end += HEADER + size;
}

/* _put_plain, encrypted; takes 17 bytes more. */
template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::_put_sealed(const ca::u8 type, const ca::usz size) noexcept -> ca::result<void> {

	ca::byte* const header = _out + _out_end;
	ca::byte* const text = header + HEADER;
	text[size] = type;
	put_header(header, APPLICATION_DATA, size + 1U + TAG);
	if (!_writes.seal(_crypto, ca::span<const ca::byte>{header, HEADER}, ca::span<ca::byte>{text, size + 1U}, ca::span<ca::byte>{text + size + 1U, TAG})) [[unlikely]]
		return refused(ca::tls::alert::internal_error);
	_out_end += HEADER + size + 1U + TAG;
	return ca::result<void>{};
}

/* Tells the peer the keys change, and changes them; asks nothing of its own. */
template <typename H>
[[nodiscard]] auto ca::tls::impl::basic_engine_core<H>::_put_update(void) noexcept -> ca::result<void> {

	const ca::byte message[5] = {ca::tls::impl::KEY_UPDATE, 0U, 0U, 1U, 0U};
	ca::copy_bytes(_out + _out_end + HEADER, message, sizeof(message));
	_owes_update = false;
	const auto sealed = this->_put_sealed(HANDSHAKE, sizeof(message));
	if (!sealed) [[unlikely]]
		return sealed.propagate();
	return _writes.update(_crypto) ? ca::result<void>{} : ca::result<void>{refused(ca::tls::alert::internal_error)};
}

template <typename H>
auto ca::tls::impl::basic_engine_core<H>::_put_alert(const ca::tls::alert alert) noexcept -> void {

	constexpr ca::usz WHOLE = HEADER + 2U + 1U + TAG;
	if (this->_room(WHOLE) < WHOLE) [[unlikely]]
		return;
	ca::byte* const text = _out + _out_end + HEADER;
	text[0] = alert == ca::tls::alert::close_notify ? 1U : 2U;
	text[1] = static_cast<ca::byte>(alert);
	if (_writes.is_set())
		(void)this->_put_sealed(ALERT, 2U);
	else
		this->_put_plain(ALERT, 2U);
}

/* Ends the connection, telling the peer why unless it is the one that told. */
template <typename H>
auto ca::tls::impl::basic_engine_core<H>::_fail(const ca::error error) noexcept -> void {

	_failure = error;
	 _failed = true;
	if (!_peer_closed && !_closed)
		this->_put_alert(ca::tls::alert_of(error).value_or(ca::tls::alert::internal_error));
}


// -- SIDES ------------------------------------------------------------------

template class ca::tls::impl::basic_engine_core<ca::tls::impl::server_handshake>;
template class ca::tls::impl::basic_engine_core<ca::tls::impl::client_handshake>;
