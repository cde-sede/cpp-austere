#include "1-primitives/limits.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/find_byte.hpp"
#include "1-primitives/memory/move_bytes.hpp"
#include "1-primitives/numeric/min.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/http/impl/chunk_writer.hpp"
#include "5-collections/http/impl/h1_core.hpp"
#include "5-collections/http/impl/head_rules.hpp"
#include "5-collections/http/impl/head_writer.hpp"
#include "5-collections/http/impl/same_name.hpp"
#include "5-collections/http/impl/take_field.hpp"
#include "5-collections/http/refuse.hpp"



// -- ACCESSORS --------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::h1_core::waits_for(void) const noexcept -> ca::http::impl::h1_wait {

	if (!_exchange)
		return _at == _end ? ca::http::impl::h1_wait::request : ca::http::impl::h1_wait::head;
	return _end_reported ? ca::http::impl::h1_wait::response : ca::http::impl::h1_wait::body;
}

[[nodiscard]] auto ca::http::impl::h1_core::wants_input(void) const noexcept -> bool {

	if (_ended || _body_abandoned || (_last && (!_exchange || _end_reported)))
		return false;
	return _end < _input_size || (_unconsumed == 0U && _at > _pinned);
}

[[nodiscard]] auto ca::http::impl::h1_core::sendable(void) const noexcept -> ca::usz {

	if (!_exchange || _response == response_state::waiting || _response == response_state::done)
		return 0U;
	if (_muted)
		return ca::limits<ca::usz>::max();
	const ca::usz room = this->_free_output();
	if (_response != response_state::chunked)
		return room;
	return ca::http::impl::chunk_room(room);
}


// -- INPUT ------------------------------------------------------------------

auto ca::http::impl::h1_core::_shift_input(const ca::usz from, const ca::usz to) noexcept -> void {

	const ca::usz by = from - to;
	ca::move_bytes(_input + to, _input + from, _end - from);
	 _at -= by;
	_end -= by;
	if (!_exchange)
		_scanner.shift(by);
}

[[nodiscard]] auto ca::http::impl::h1_core::input_window(void) noexcept -> ca::span<char> {

	if (!this->wants_input())
		return ca::span<char>{};
	if (_unconsumed == 0U && _at > _pinned && (_at == _end || _input_size - _end < _input_size / 4U))
		this->_shift_input(_at, _pinned);
	return ca::span<char>{_input + _end, _input_size - _end};
}

[[nodiscard]] auto ca::http::impl::h1_core::consume(const ca::u64 stream, const ca::usz count) noexcept -> ca::result<void> {

	if (!_exchange || stream != _stream) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	if (count > _unconsumed) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	_unconsumed -= count;
	return ca::result<void>{};
}

[[nodiscard]] auto ca::http::impl::h1_core::next_event(void) noexcept -> ca::result<ca::optional<ca::http::event>> {

	using event = ca::optional<ca::http::event>;

	for (;;) {
		if (!_exchange)
			return this->_next_request();

		const bool answered = _response == response_state::done;
		if (!_end_reported) {
			if (answered && (_body_abandoned || _drained + _body.known_left() > DRAIN_LIMIT)) {
				this->_end_exchange();
				_last = true;
				continue;
			}
			if (_body_abandoned)
				return event{};
			ca::span<const ca::byte> bytes{};
			switch (_body.next(_input, _at, _end, bytes)) {
			case ca::http::impl::body_step::bytes:
				_expects_continue = false;
				if (answered) {
					_drained += bytes.size();
					continue;
				}
				_unconsumed += bytes.size();
				return event{ca::http::event{ca::http::event_kind::body, _stream, _request, bytes}};
			case ca::http::impl::body_step::done:
				_end_reported = true;
				_expects_continue = false;
				if (!answered)
					return event{ca::http::event{ca::http::event_kind::end, _stream, _request, ca::span<const ca::byte>{}}};
				break;
			case ca::http::impl::body_step::more:
				if (_ended) {
					this->refuse(400U);
					return ca::http::refuse(400U);
				}
				if (_expects_continue && _response == response_state::waiting && this->_reserve_output(25U)) {
					this->_append("HTTP/1.1 100 Continue\r\n\r\n");
					_expects_continue = false;
				}
				return event{};
			case ca::http::impl::body_step::failed:
				const ca::u32 refusal = _body.refusal();
				this->refuse(refusal);
				return ca::http::refuse(refusal);
			}
		}
		if (_response != response_state::done)
			return event{};
		this->_end_exchange();
	}
}

[[nodiscard]] auto ca::http::impl::h1_core::_next_request(void) noexcept -> ca::result<ca::optional<ca::http::event>> {

	using event = ca::optional<ca::http::event>;

	if (_last || this->_free_output() < _output_size / 2U)
		return event{};
	if (!_blank_skipped && _end - _at >= 2U && _input[_at] == '\r' && _input[_at + 1U] == '\n') {
		_at += 2U;
		_blank_skipped = true;
		_scanner.restart(_at);
	}

	ca::u32 refusal = 0U;
	ca::usz head_end = 0U;
	switch (_scanner.scan(_input, _at, _end, _max_head, head_end)) {
	case ca::http::impl::head_scan::more:
		_last = _ended;
		return event{};
	case ca::http::impl::head_scan::whole:
		break;
	case ca::http::impl::head_scan::broken:
		refusal = 400U;
		break;
	case ca::http::impl::head_scan::first_line_too_long:
		refusal = 414U;
		break;
	case ca::http::impl::head_scan::too_long:
		refusal = 431U;
		break;
	}
	if (refusal == 0U && _at != 0U && head_end > _max_head) {
		const ca::usz by = _at;
		this->_shift_input(_at, 0U);
		head_end -= by;
	}
	if (refusal == 0U)
		refusal = this->_parse_head(head_end);
	if (refusal != 0U) {
		this->refuse(refusal);
		return ca::http::refuse(refusal);
	}
	return event{ca::http::event{ca::http::event_kind::request, _stream, _request, ca::span<const ca::byte>{}}};
}

/* The status refusing the request, 0 when it is taken: the exchange is open then. */
[[nodiscard]] auto ca::http::impl::h1_core::_parse_head(const ca::usz head_end) noexcept -> ca::u32 {

	char* at = _input + _at;
	char* const end = _input + head_end - 2U;
	const char* const first_line = ca::find_byte(at, '\n', static_cast<ca::usz>(end - at));
	if (first_line == nullptr)
		return 400U;

	_request = ca::http::request{};
	const ca::u32 refused = this->_parse_request_line(ca::sv::str{at, static_cast<ca::usz>(first_line - at) - 1U});
	if (refused != 0U)
		return refused;
	const bool persistent = _request._version == ca::http::version::http_1_1;
	const bool absolute = !_request._authority.empty();

	ca::usz count = 0U;
	ca::usz hosts = 0U;
	bool chunked = false;
	bool close = false;
	bool keep = false;
	bool expects = false;
	at += static_cast<ca::usz>(first_line - at) + 1U;
	while (at != end) {
		ca::http::field field{};
		if (!ca::http::impl::take_field(at, end, field))
			return 400U;
		const ca::sv::str name = field.name();
		const ca::sv::str value = field.value();
		bool listed = true;
		switch (name.size()) {
		case 4U:
			if (name == "host") {
				if (++hosts > 1U || !ca::http::impl::is_authority(value))
					return 400U;
				if (!absolute)
					_request._authority = value;
				listed = false;
			}
			break;
		case 6U:
			if (name == "expect") {
				if (!ca::http::impl::same_name(value, "100-continue"))
					return 417U;
				expects = true;
				 listed = false;
			}
			break;
		case 7U:
			listed = name != "upgrade";
			break;
		case 10U:
			if (name == "connection") {
				 close = close || ca::http::impl::lists(value, "close");
				  keep = keep || ca::http::impl::lists(value, "keep-alive");
				listed = false;
			}
			else if (name == "keep-alive")
				listed = false;
			break;
		case 14U:
			if (name == "content-length") {
				ca::u64 length = 0U;
				if (_request._content_length.has_value() || !ca::http::impl::parse_length(value, length))
					return 400U;
				_request._content_length = length;
			}
			break;
		case 16U:
			listed = name != "proxy-connection";
			break;
		case 17U:
			if (name == "transfer-encoding") {
				if (chunked || !persistent)
					return 400U;
				if (!ca::http::impl::same_name(value, "chunked"))
					return 501U;
				chunked = true;
				 listed = false;
			}
			break;
		default:
			break;
		}
		if (!listed)
			continue;
		if (count == _max_fields)
			return 431U;
		_fields[count++] = field;
	}

	if ((persistent && hosts == 0U) || (chunked && _request._content_length.has_value()))
		return 400U;
	const ca::u64 length = _request._content_length.value_or(0U);
	if (length > _max_body)
		return 413U;

	 _request._fields = ca::http::fields{ca::borrowed_slice<const ca::http::field>{_fields, count}};
	            _last = _last || close || (!persistent && !keep);
	          _pinned = head_end;
	              _at = head_end;
	        _exchange = true;
	    _end_reported = false;
	_expects_continue = expects && persistent && (chunked || length != 0U);
	         _drained = 0U;
	        _response = response_state::waiting;
	if (chunked)
		_body.start_chunked();
	else
		_body.start_fixed(length);
	++_stream;
	return 0U;
}

[[nodiscard]] auto ca::http::impl::h1_core::_parse_request_line(const ca::sv::str line) noexcept -> ca::u32 {

	const ca::optional<ca::usz> first = line.find(' ');
	const ca::optional<ca::usz> last = line.find_last(' ');
	if (!first || !last || *first == *last)
		return 400U;
	const ca::sv::str method = line.prefix(*first);
	const ca::sv::str target = line.slice(*first + 1U, *last - *first - 1U);
	const ca::sv::str version = line.without_prefix(*last + 1U);
	if (!ca::http::impl::is_token(method) || target.empty())
		return 400U;
	if (version.size() != 8U || !version.starts_with("HTTP/") || version[6U] != '.' || version[5U] < '0' || version[5U] > '9' || version[7U] < '0' || version[7U] > '9')
		return 400U;
	if (version[5U] != '1')
		return 505U;
	 _request._method = method;
	_request._version = version[7U] == '0' ? ca::http::version::http_1_0 : ca::http::version::http_1_1;
	if (method == "CONNECT")
		return 501U;
	return this->_parse_target(target);
}

[[nodiscard]] auto ca::http::impl::h1_core::_parse_target(const ca::sv::str target) noexcept -> ca::u32 {

	for (const char c : target)
		if (c <= ' ' || c == '\x7F' || c == '#')
			return 400U;

	ca::sv::str rest = target;
	if (target[0U] != '/') {
		if (target == "*") {
			_request._path = target;
			return _request._method == "OPTIONS" ? 0U : 400U;
		}
		const ca::optional<ca::usz> colon = target.find("://");
		if (!colon || !(ca::http::impl::same_name(target.prefix(*colon), "http") || ca::http::impl::same_name(target.prefix(*colon), "https")))
			return 400U;
		rest = target.without_prefix(*colon + 3U);
		ca::usz size = 0U;
		while (size < rest.size() && rest[size] != '/' && rest[size] != '?')
			++size;
		_request._authority = rest.prefix(size);
		if (size == 0U || !ca::http::impl::is_authority(_request._authority))
			return 400U;
		rest = rest.without_prefix(size);
	}
	const ca::optional<ca::usz> mark = rest.find('?');
	 _request._path = mark ? rest.prefix(*mark) : rest;
	_request._query = mark ? rest.without_prefix(*mark + 1U) : ca::sv::str{};
	if (_request._path.empty())
		_request._path = "/";
	return 0U;
}

auto ca::http::impl::h1_core::_end_exchange(void) noexcept -> void {

	        _exchange = false;
	    _end_reported = false;
	   _blank_skipped = false;
	_expects_continue = false;
	  _body_abandoned = false;
	           _muted = false;
	        _response = response_state::waiting;
	          _pinned = 0U;
	      _unconsumed = 0U;
	_body.start_fixed(0U);
	_scanner.restart(_at);
}


// -- OUTPUT -----------------------------------------------------------------

/* Makes count bytes of room at _output_end, moving what waits when it takes that. */
[[nodiscard]] auto ca::http::impl::h1_core::_reserve_output(const ca::usz count) noexcept -> bool {

	if (_output_size - _output_end >= count)
		return true;
	if (this->_free_output() < count)
		return false;
	ca::move_bytes(_output, _output + _output_at, _output_end - _output_at);
	_output_end -= _output_at;
	 _output_at = 0U;
	return true;
}

/* Appends text, room already made. */
auto ca::http::impl::h1_core::_append(const ca::sv::str text) noexcept -> void {

	ca::copy_bytes(_output + _output_end, text.data(), text.size());
	_output_end += text.size();
}

auto ca::http::impl::h1_core::sent(const ca::usz count) noexcept -> void {

	_output_at += count;
	if (_output_at == _output_end) {
		 _output_at = 0U;
		_output_end = 0U;
	}
}

[[nodiscard]] auto ca::http::impl::h1_core::begin(const ca::u64 stream, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::optional<ca::u64> length, const ca::sv::str date) noexcept -> ca::result<void> {

	if (!_exchange || stream != _stream) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	const bool bodyless = status == 204U || status == 304U;
	const bool sized = length.has_value();
	if (_response != response_state::waiting || status < 200U || status > 999U || (status == 204U && length.value_or(0U) != 0U)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};

	(void)this->_reserve_output(this->_free_output());
	const bool persistent = _request._version == ca::http::version::http_1_1;
	const bool last = _last || _expects_continue || (!persistent && !sized && !bodyless);
	bool dated = date.empty();
	ca::http::impl::head_writer out{_output + _output_end, _output + _output_size - ca::http::impl::FINAL_CHUNK.size(), true};
	out.put_status(status);
	for (const ca::http::field& f : fields) {
		if (!ca::http::impl::is_response_field(f)) [[unlikely]]
			return ca::failure{ca::errc::invalid_argument};
		dated = dated || ca::http::impl::same_name(f.name(), "date");
		out.put_field(f.name(), f.value());
	}
	if (!dated)
		out.put_field("date", date);
	if (sized && !bodyless) {
		out.put("content-length: ");
		out.put_number(*length);
		out.put("\r\n");
	}
	else if (!bodyless && persistent)
		out.put("transfer-encoding: chunked\r\n");
	if (last)
		out.put("connection: close\r\n");
	else if (!persistent)
		out.put("connection: keep-alive\r\n");
	out.put("\r\n");
	if (!out._fits) [[unlikely]]
		return ca::failure{ca::errc::no_space};

	    _output_end = static_cast<ca::usz>(out._at - _output);
	          _last = last;
	_body_abandoned = _expects_continue;
	         _muted = bodyless || _request._method == "HEAD";
	 _response_left = length.value_or(0U);
	      _response = sized || bodyless ? response_state::fixed : (persistent ? response_state::chunked : response_state::until_close);
	return ca::result<void>{};
}

[[nodiscard]] auto ca::http::impl::h1_core::send(const ca::u64 stream, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	if (!_exchange || stream != _stream) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	if (_response == response_state::waiting || _response == response_state::done || (_response == response_state::fixed && !_muted && bytes.size() > _response_left)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};

	const ca::usz count = ca::min(bytes.size(), this->sendable());
	if (_response == response_state::fixed && !_muted)
		_response_left -= count;
	if (count == 0U || _muted)
		return count;
	const ca::sv::str text{reinterpret_cast<const char*>(bytes.data()), count};
	if (_response != response_state::chunked) {
		(void)this->_reserve_output(count);
		this->_append(text);
		return count;
	}
	(void)this->_reserve_output(count + ca::http::impl::CHUNK_FRAME + ca::http::impl::FINAL_CHUNK.size());
	_output_end = static_cast<ca::usz>(ca::http::impl::write_chunk(_output + _output_end, text) - _output);
	return count;
}

[[nodiscard]] auto ca::http::impl::h1_core::finish(const ca::u64 stream) noexcept -> ca::result<void> {

	if (!_exchange || stream != _stream) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	if (_response == response_state::waiting || _response == response_state::done || (_response == response_state::fixed && !_muted && _response_left != 0U)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	if (_response == response_state::chunked && !_muted) {
		(void)this->_reserve_output(ca::http::impl::FINAL_CHUNK.size());
		this->_append(ca::http::impl::FINAL_CHUNK);
	}
	_response = response_state::done;
	return ca::result<void>{};
}

[[nodiscard]] auto ca::http::impl::h1_core::respond(const ca::u64 stream, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::span<const ca::byte> body, const ca::sv::str date) noexcept -> ca::result<void> {

	(void)this->_reserve_output(this->_free_output());
	const ca::usz end = _output_end;
	const bool last = _last;
	const auto begun = this->begin(stream, status, fields, ca::optional<ca::u64>{body.size()}, date);
	if (!begun) [[unlikely]]
		return begun.propagate();
	if (this->sendable() < body.size()) [[unlikely]] {
		    _output_end = end;
		          _last = last;
		         _muted = false;
		_body_abandoned = false;
		      _response = response_state::waiting;
		return ca::failure{ca::errc::no_space};
	}
	const auto taken = this->send(stream, body);
	if (!taken) [[unlikely]]
		return taken.propagate();
	return this->finish(stream);
}

auto ca::http::impl::h1_core::refuse(const ca::u32 status) noexcept -> void {

	const bool answers = !_exchange || _response == response_state::waiting;
	_at = _end;
	this->_end_exchange();
	_last = true;
	if (!answers)
		return;
	(void)this->_reserve_output(this->_free_output());
	ca::http::impl::head_writer out{_output + _output_end, _output + _output_size, true};
	out.put_status(status);
	out.put("content-length: 0\r\nconnection: close\r\n\r\n");
	if (out._fits)
		_output_end = static_cast<ca::usz>(out._at - _output);
}
