#include "1-primitives/limits.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/find_byte.hpp"
#include "1-primitives/memory/move_bytes.hpp"
#include "1-primitives/numeric/min.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/http/impl/chunk_writer.hpp"
#include "5-collections/http/impl/h1_client_core.hpp"
#include "5-collections/http/impl/has_control.hpp"
#include "5-collections/http/impl/head_rules.hpp"
#include "5-collections/http/impl/head_writer.hpp"
#include "5-collections/http/impl/same_name.hpp"
#include "5-collections/http/impl/take_field.hpp"


namespace {

	[[nodiscard]] constexpr auto is_digit(const char c) noexcept -> bool {
		return c >= '0' && c <= '9';
	}

	/* Methods whose request does the same sent twice (RFC 9110 9.2.2). */
	[[nodiscard]] auto is_idempotent(const ca::sv::str method) noexcept -> bool {
		return method == "GET" || method == "HEAD" || method == "PUT" || method == "DELETE" || method == "OPTIONS" || method == "TRACE";
	}

	/* Methods that say nothing about a body they come without (RFC 9110 8.6). */
	[[nodiscard]] auto expects_no_body(const ca::sv::str method) noexcept -> bool {
		return method == "GET" || method == "HEAD" || method == "DELETE" || method == "OPTIONS" || method == "TRACE";
	}

	[[nodiscard]] auto is_target(const ca::sv::str target, const ca::sv::str method) noexcept -> bool {

		if (target == "*")
			return method == "OPTIONS";
		for (const char c : target)
			if (c <= ' ' || c == '\x7F' || c == '#')
				return false;
		return target.starts_with("/");
	}

} // namespace


// -- ACCESSORS --------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::h1_client_core::wants_input(void) const noexcept -> bool {

	if (_ended || (_last && !_exchange))
		return false;
	return !_exchange || _end < _input_size || (_unconsumed == 0U && _at > _pinned);
}

[[nodiscard]] auto ca::http::impl::h1_client_core::sendable(void) const noexcept -> ca::usz {

	if (!_exchange || _request == request_state::done)
		return 0U;
	if (_dropping)
		return ca::limits<ca::usz>::max();
	const ca::usz room = this->_free_output();
	return _request == request_state::chunked ? ca::http::impl::chunk_room(room) : room;
}


// -- INPUT ------------------------------------------------------------------

auto ca::http::impl::h1_client_core::_shift_input(const ca::usz from, const ca::usz to) noexcept -> void {

	const ca::usz by = from - to;
	ca::move_bytes(_input + to, _input + from, _end - from);
	 _at -= by;
	_end -= by;
	if (!_head_read)
		_scanner.shift(by);
}

[[nodiscard]] auto ca::http::impl::h1_client_core::input_window(void) noexcept -> ca::span<char> {

	if (!this->wants_input())
		return ca::span<char>{};
	if (!_exchange)
		return ca::span<char>{_input, _input_size};
	if (_unconsumed == 0U && _at > _pinned && (_at == _end || _input_size - _end < _input_size / 4U))
		this->_shift_input(_at, _pinned);
	return ca::span<char>{_input + _end, _input_size - _end};
}

auto ca::http::impl::h1_client_core::received(const ca::usz count) noexcept -> void {

	if (count == 0U)
		return;
	_last = _last || !_exchange;
	if (!_exchange)
		return;
	 _end += count;
	_heard = true;
}

[[nodiscard]] auto ca::http::impl::h1_client_core::consume(const ca::u64 stream, const ca::usz count) noexcept -> ca::result<void> {

	if (!_exchange || stream != _stream) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	if (count > _unconsumed) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	_unconsumed -= count;
	return ca::result<void>{};
}

[[nodiscard]] auto ca::http::impl::h1_client_core::next_event(void) noexcept -> ca::result<ca::optional<ca::http::response_event>> {

	using event = ca::optional<ca::http::response_event>;

	if (!_exchange)
		return event{};
	if (!_head_read) {
		const auto read = this->_read_head();
		if (!read) [[unlikely]]
			return this->_fail(read.error());
		if (!*read)
			return event{};
		return event{ca::http::response_event{ca::http::response_event_kind::response, _stream, _response, ca::span<const ca::byte>{}}};
	}

	ca::span<const ca::byte> bytes{};
	switch (_body.next(_input, _at, _end, bytes)) {
	case ca::http::impl::body_step::bytes:
		_unconsumed += bytes.size();
		return event{ca::http::response_event{ca::http::response_event_kind::body, _stream, _response, bytes}};
	case ca::http::impl::body_step::more:
		if (!_ended)
			return event{};
		if (_cut || !_body.is_until_close())
			return this->_fail(ca::errc::connection_reset);
		break;
	case ca::http::impl::body_step::done:
		break;
	case ca::http::impl::body_step::failed:
		return this->_fail(_body.refusal() == 400U ? ca::errc::protocol_error : ca::errc::no_space);
	}
	if (_unconsumed != 0U)
		return event{};
	this->_end_exchange();
	return event{ca::http::response_event{ca::http::response_event_kind::end, _stream, _response, ca::span<const ca::byte>{}}};
}

[[nodiscard]] auto ca::http::impl::h1_client_core::_fail(const ca::error why) noexcept -> ca::failure<ca::error> {

	this->abandon();
	return ca::failure{why};
}

/* Reads the next head that is not informational; false when it is not whole yet. */
[[nodiscard]] auto ca::http::impl::h1_client_core::_read_head(void) noexcept -> ca::result<bool> {
	for (;;) {
		ca::usz head_end = 0U;
		switch (_scanner.scan(_input, _at, _end, _max_head, head_end)) {
		case ca::http::impl::head_scan::more:
			if (_ended)
				return ca::failure{ca::errc::connection_reset};
			return false;
		case ca::http::impl::head_scan::whole:
			break;
		case ca::http::impl::head_scan::broken:
			return ca::failure{ca::errc::protocol_error};
		case ca::http::impl::head_scan::first_line_too_long:
		case ca::http::impl::head_scan::too_long:
			return ca::failure{ca::errc::no_space};
		}
		if (_at != 0U && head_end > _max_head) {
			const ca::usz by = _at;
			this->_shift_input(_at, 0U);
			head_end -= by;
		}
		const auto parsed = this->_parse_head(head_end);
		if (!parsed) [[unlikely]]
			return parsed.propagate();
		_at = head_end;
		if (_response._status >= 200U) {
			   _pinned = head_end;
			_head_read = true;
			return true;
		}
		if (_response._status == 101U || ++_interims > MAX_INTERIMS)
			return ca::failure{ca::errc::protocol_error};
		_scanner.restart(_at);
	}
}

[[nodiscard]] auto ca::http::impl::h1_client_core::_parse_head(const ca::usz head_end) noexcept -> ca::result<void> {

	char* at = _input + _at;
	char* const end = _input + head_end - 2U;
	const char* const first_line = ca::find_byte(at, '\n', static_cast<ca::usz>(end - at));
	_response = ca::http::response{};
	if (first_line == nullptr || !this->_parse_status_line(ca::sv::str{at, static_cast<ca::usz>(first_line - at) - 1U}))
		return ca::failure{ca::errc::protocol_error};
	const bool persistent = _response._version == ca::http::version::http_1_1;
	const bool bodyless = _is_head || _response._status < 200U || _response._status == 204U || _response._status == 304U;

	ca::usz count = 0U;
	bool chunked = false;
	bool close = false;
	bool keep = false;
	at += static_cast<ca::usz>(first_line - at) + 1U;
	while (at != end) {
		ca::http::field field{};
		if (!ca::http::impl::take_field(at, end, field))
			return ca::failure{ca::errc::protocol_error};
		const ca::sv::str name = field.name();
		const ca::sv::str value = field.value();
		if (name == "connection") {
			close = close || ca::http::impl::lists(value, "close");
			 keep = keep || ca::http::impl::lists(value, "keep-alive");
			continue;
		}
		if (name == "keep-alive" || name == "proxy-connection" || name == "upgrade")
			continue;
		if (name == "transfer-encoding") {
			if (chunked || !persistent || !ca::http::impl::same_name(value, "chunked"))
				return ca::failure{ca::errc::protocol_error};
			chunked = true;
			continue;
		}
		if (name == "content-length") {
			ca::u64 length = 0U;
			if (_response._content_length.has_value() || !ca::http::impl::parse_length(value, length))
				return ca::failure{ca::errc::protocol_error};
			_response._content_length = length;
		}
		if (count == _max_fields)
			return ca::failure{ca::errc::no_space};
		_fields[count++] = field;
	}
	_response._fields = ca::http::fields{ca::borrowed_slice<const ca::http::field>{_fields, count}};
	if (chunked && _response._content_length.has_value())
		return ca::failure{ca::errc::protocol_error};

	const bool sized = _response._content_length.has_value();
	const ca::u64 length = _response._content_length.value_or(0U);
	if (!bodyless && length > _max_body)
		return ca::failure{ca::errc::no_space};
	if (bodyless || (sized && !chunked))
		_body.start_fixed(bodyless ? 0U : length);
	else if (chunked)
		_body.start_chunked();
	else
		_body.start_until_close();
	_last = _last || close || (!persistent && !keep) || _body.is_until_close();
	return ca::result<void>{};
}

[[nodiscard]] auto ca::http::impl::h1_client_core::_parse_status_line(const ca::sv::str line) noexcept -> bool {

	if (line.size() < 12U || !line.starts_with("HTTP/1.") || !is_digit(line[7U]) || line[8U] != ' ')
		return false;
	if (!is_digit(line[9U]) || line[9U] == '0' || !is_digit(line[10U]) || !is_digit(line[11U]) || (line.size() > 12U && line[12U] != ' '))
		return false;
	if (ca::http::impl::has_control(line))
		return false;
	_response._version = line[7U] == '0' ? ca::http::version::http_1_0 : ca::http::version::http_1_1;
	 _response._status = static_cast<ca::u32>(line[9U] - '0') * 100U + static_cast<ca::u32>(line[10U] - '0') * 10U + static_cast<ca::u32>(line[11U] - '0');
	return true;
}

/* The response is whole. The connection goes on only when both sides are done with the exchange:
   bytes the peer sent past it, or a request it did not wait for the end of, leave no way to tell
   where the next response starts. */
auto ca::http::impl::h1_client_core::_end_exchange(void) noexcept -> void {

	if (_request != request_state::done || _output_at != _output_end || _at != _end)
		_last = true;
	  _exchange = false;
	   _request = request_state::done;
	 _output_at = 0U;
	_output_end = 0U;
}

auto ca::http::impl::h1_client_core::abandon(void) noexcept -> void {

	_unconsumed = 0U;
	      _last = true;
	this->_end_exchange();
}


// -- OUTPUT -----------------------------------------------------------------

/* Makes count bytes of room at _output_end, there being as many free, moving what waits when it
   takes that: what was sent is lost for a replay then. */
auto ca::http::impl::h1_client_core::_reserve_output(const ca::usz count) noexcept -> void {

	if (_output_size - _output_end >= count)
		return;
	ca::move_bytes(_output, _output + _output_at, _output_end - _output_at);
	_output_end -= _output_at;
	 _output_at = 0U;
	     _moved = true;
}

[[nodiscard]] auto ca::http::impl::h1_client_core::begin(const ca::sv::str method, const ca::sv::str target, const ca::sv::str authority, const ca::borrowed_slice<const ca::http::field> fields, const ca::optional<ca::u64> length) noexcept -> ca::result<ca::u64> {

	if (_exchange) [[unlikely]]
		return ca::failure{ca::errc::busy};
	if (!this->is_ready()) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	if (!ca::http::impl::is_token(method) || method == "CONNECT" || !is_target(target, method) || authority.empty() || !ca::http::impl::is_authority(authority)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};

	ca::http::impl::head_writer out{_output, _output + _output_size - ca::http::impl::FINAL_CHUNK.size(), true};
	out.put(method);
	out.put(" ");
	out.put(target);
	out.put(" HTTP/1.1\r\nhost: ");
	out.put(authority);
	out.put("\r\n");
	for (const ca::http::field& f : fields) {
		if (!ca::http::impl::is_request_field(f)) [[unlikely]]
			return ca::failure{ca::errc::invalid_argument};
		out.put_field(f.name(), f.value());
	}
	if (!length.has_value())
		out.put("transfer-encoding: chunked\r\n");
	else if (length.value_or(0U) != 0U || !expects_no_body(method)) {
		out.put("content-length: ");
		out.put_number(length.value_or(0U));
		out.put("\r\n");
	}
	out.put("\r\n");
	if (!out._fits) [[unlikely]]
		return ca::failure{ca::errc::no_space};

	           _at = 0U;
	          _end = 0U;
	       _pinned = 0U;
	   _unconsumed = 0U;
	    _output_at = 0U;
	   _output_end = static_cast<ca::usz>(out._at - _output);
	 _request_left = length.value_or(0U);
	     _interims = 0U;
	     _response = ca::http::response{};
	      _request = length.has_value() ? request_state::fixed : request_state::chunked;
	     _exchange = true;
	    _head_read = false;
	      _is_head = method == "HEAD";
	   _idempotent = is_idempotent(method);
	        _moved = false;
	     _dropping = false;
	        _heard = false;
	_scanner.restart(0U);
	return ++_stream;
}

[[nodiscard]] auto ca::http::impl::h1_client_core::send(const ca::u64 stream, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	if (!_exchange || stream != _stream) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	if (_request == request_state::done || (_request == request_state::fixed && bytes.size() > _request_left)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};

	const ca::usz count = ca::min(bytes.size(), this->sendable());
	if (_request == request_state::fixed)
		_request_left -= count;
	if (count == 0U || _dropping)
		return count;
	const ca::sv::str text{reinterpret_cast<const char*>(bytes.data()), count};
	if (_request == request_state::chunked) {
		this->_reserve_output(count + ca::http::impl::CHUNK_FRAME + ca::http::impl::FINAL_CHUNK.size());
		_output_end = static_cast<ca::usz>(ca::http::impl::write_chunk(_output + _output_end, text) - _output);
		return count;
	}
	this->_reserve_output(count);
	ca::copy_bytes(_output + _output_end, text.data(), count);
	_output_end += count;
	return count;
}

[[nodiscard]] auto ca::http::impl::h1_client_core::finish(const ca::u64 stream) noexcept -> ca::result<void> {

	if (!_exchange || stream != _stream) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	if (_request == request_state::done || (_request == request_state::fixed && _request_left != 0U)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	if (_request == request_state::chunked && !_dropping) {
		constexpr ca::sv::str last = ca::http::impl::FINAL_CHUNK;
		this->_reserve_output(last.size());
		ca::copy_bytes(_output + _output_end, last.data(), last.size());
		_output_end += last.size();
	}
	_request = request_state::done;
	return ca::result<void>{};
}

auto ca::http::impl::h1_client_core::stop_sending(void) noexcept -> void {

	_output_at = _output_end;
	    _moved = true;
	 _dropping = true;
	     _last = true;
}

auto ca::http::impl::h1_client_core::replay(void) noexcept -> void {

	_output_at = 0U;
	     _last = false;
	    _ended = false;
	      _cut = false;
}
