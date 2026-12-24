#include "1-primitives/limits.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/find_byte.hpp"
#include "1-primitives/memory/move_bytes.hpp"
#include "1-primitives/numeric/min.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/http/impl/h1_core.hpp"
#include "5-collections/http/impl/has_control.hpp"
#include "5-collections/http/impl/head_rules.hpp"
#include "5-collections/http/impl/reason_of.hpp"
#include "5-collections/http/impl/same_name.hpp"
#include "5-collections/http/impl/token_bytes.hpp"
#include "5-collections/http/refuse.hpp"


namespace {

	constexpr ca::usz MAX_CHUNK_LINE = 1024U;
	constexpr ca::u64 MAX_U64 = ca::limits<ca::u64>::max();
	constexpr ca::usz DECIMAL_DIGITS = 20U;

	/* The run of name bytes at the start of text, lowercased in place when lower. */
	template <bool lower>
	[[nodiscard]] auto token_size(char* const text, const ca::usz size) noexcept -> ca::usz {

		ca::usz at = 0U;
		for (; at < size; ++at) {
			const char c = ca::http::impl::TOKEN_BYTES[text[at]];
			if (c == '\0')
				break;
			if constexpr (lower)
				text[at] = c;
		}
		return at;
	}

	/* The value of c as a hexadecimal digit, 16 when it is none. */
	[[nodiscard]] constexpr auto hex_value(const char c) noexcept -> ca::u32 {

		if (c >= '0' && c <= '9')
			return static_cast<ca::u32>(c - '0');
		if (c >= 'a' && c <= 'f')
			return static_cast<ca::u32>(c - 'a') + 10U;
		if (c >= 'A' && c <= 'F')
			return static_cast<ca::u32>(c - 'A') + 10U;
		return 16U;
	}

	/* Whether list, comma-separated tokens, holds lower. */
	[[nodiscard]] auto lists(const ca::sv::str list, const ca::sv::str lower) noexcept -> bool {

		for (const ca::sv::str item : list.split(","))
			if (ca::http::impl::same_name(ca::http::impl::without_blanks(item), lower))
				return true;
		return false;
	}

	/* Writes text after text up to a limit; what does not fit is dropped and remembered. */
	struct head_writer final {

			using self = head_writer;

			char* _at;
			char* _limit;
			bool _fits;

			auto put(const ca::sv::str text) noexcept -> void {

				if (text.size() > static_cast<ca::usz>(_limit - _at)) [[unlikely]] {
					_fits = false;
					return;
				}
				ca::copy_bytes(_at, text.data(), text.size());
				_at += text.size();
			}

			auto put_name(const ca::sv::str name) noexcept -> void {

				if (name.size() > static_cast<ca::usz>(_limit - _at)) [[unlikely]] {
					_fits = false;
					return;
				}
				for (const char c : name)
					*_at++ = ca::http::impl::TOKEN_BYTES[c];
			}

			auto put_number(ca::u64 value) noexcept -> void {

				char digits[DECIMAL_DIGITS];
				ca::usz first = DECIMAL_DIGITS;
				do {
					digits[--first] = static_cast<char>('0' + value % 10U);
					value /= 10U;
				} while (value != 0U);
				this->put(ca::sv::str{digits + first, DECIMAL_DIGITS - first});
			}

			auto put_status(const ca::u32 status) noexcept -> void {

				this->put("HTTP/1.1 ");
				this->put_number(status);
				this->put(" ");
				this->put(ca::http::impl::reason_of(status));
				this->put("\r\n");
			}

			auto put_field(const ca::sv::str name, const ca::sv::str value) noexcept -> void {

				this->put_name(name);
				this->put(": ");
				this->put(value);
				this->put("\r\n");
			}

	}; // struct head_writer

} // namespace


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
	return room > FINAL_CHUNK + CHUNK_FRAME ? room - FINAL_CHUNK - CHUNK_FRAME : 0U;
}


// -- INPUT ------------------------------------------------------------------

auto ca::http::impl::h1_core::_shift_input(const ca::usz from, const ca::usz to) noexcept -> void {

	const ca::usz by = from - to;
	ca::move_bytes(_input + to, _input + from, _end - from);
	 _at -= by;
	_end -= by;
	if (_exchange)
		return;
	_scanned -= by;
	   _line -= by;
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
			if (answered && (_body_abandoned || _drained + (_body == body_state::fixed ? _body_left : 0U) > DRAIN_LIMIT)) {
				this->_end_exchange();
				_last = true;
				continue;
			}
			if (_body_abandoned)
				return event{};
			ca::span<const ca::byte> bytes{};
			switch (this->_next_body(bytes)) {
			case body_step::bytes:
				_expects_continue = false;
				if (answered) {
					_drained += bytes.size();
					continue;
				}
				_unconsumed += bytes.size();
				return event{ca::http::event{ca::http::event_kind::body, _stream, _request, bytes}};
			case body_step::done:
				_end_reported = true;
				if (!answered)
					return event{ca::http::event{ca::http::event_kind::end, _stream, _request, ca::span<const ca::byte>{}}};
				break;
			case body_step::more:
				if (_ended) {
					this->refuse(400U);
					return ca::http::refuse(400U);
				}
				if (_expects_continue && _response == response_state::waiting && this->_reserve_output(25U)) {
					this->_append("HTTP/1.1 100 Continue\r\n\r\n");
					_expects_continue = false;
				}
				return event{};
			case body_step::failed:
				this->refuse(_refusal);
				return ca::http::refuse(_refusal);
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
		      _scanned = _at;
		         _line = _at;
		_blank_skipped = true;
	}

	ca::u32 refusal = 0U;
	ca::usz head_end = 0U;
	while (head_end == 0U && refusal == 0U) {
		const char* const found = ca::find_byte(_input + _scanned, '\n', _end - _scanned);
		if (found == nullptr) {
			_scanned = _end;
			break;
		}
		const ca::usz at = static_cast<ca::usz>(found - _input);
		if (at - _at >= _max_head)
			break;
		if (at == _line || _input[at - 1U] != '\r')
			refusal = 400U;
		else if (at - 1U == _line)
			head_end = at + 1U;
		_scanned = at + 1U;
		if (head_end == 0U)
			_line = _scanned;
	}
	if (refusal == 0U && (head_end == 0U ? _end : head_end) - _at > _max_head)
		refusal = _line == _at ? 414U : 431U;
	if (refusal == 0U && head_end == 0U) {
		_last = _ended;
		return event{};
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
		const ca::usz left = static_cast<ca::usz>(end - at);
		const ca::usz size = static_cast<ca::usz>(ca::find_byte(at, '\n', left) - at) - 1U;
		const ca::usz name_size = token_size<true>(at, size);
		if (name_size == 0U || name_size == size || at[name_size] != ':')
			return 400U;
		const ca::sv::str name{at, name_size};
		const ca::sv::str value = ca::http::impl::without_blanks(ca::sv::str{at + name_size + 1U, size - name_size - 1U});
		if (ca::http::impl::has_control(value))
			return 400U;
		at += size + 2U;

		bool listed = true;
		switch (name_size) {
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
				 close = close || lists(value, "close");
				  keep = keep || lists(value, "keep-alive");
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
		_fields[count++] = ca::http::field{name, value};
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
	            _body = chunked ? body_state::chunk_size_first : (length != 0U ? body_state::fixed : body_state::done);
	       _body_left = length;
	      _body_total = 0U;
	         _drained = 0U;
	         _framing = 0U;
	        _response = response_state::waiting;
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

[[nodiscard]] auto ca::http::impl::h1_core::_next_body(ca::span<const ca::byte>& bytes) noexcept -> body_step {
	for (;;) {
		if (_body == body_state::done)
			return body_step::done;
		if (_body == body_state::fixed || _body == body_state::chunk_data) {
			if (_body_left == 0U) {
				_body = _body == body_state::fixed ? body_state::done : body_state::chunk_data_cr;
				continue;
			}
			if (_at == _end)
				return body_step::more;
			const ca::usz count = static_cast<ca::usz>(ca::min<ca::u64>(_end - _at, _body_left));
			bytes = ca::span<const char>{_input + _at, count}.bytes();
			       _at += count;
			_body_left -= count;
			return body_step::bytes;
		}
		if (_at == _end)
			return body_step::more;
		_refusal = this->_frame(_input[_at]);
		if (_refusal != 0U)
			return body_step::failed;
		++_at;
	}
}

/* Reads one byte of chunked framing; the status refusing it, 0 when it is right. */
[[nodiscard]] auto ca::http::impl::h1_core::_frame(const char c) noexcept -> ca::u32 {

	const bool control = (static_cast<ca::u8>(c) < 0x20U && c != '\t') || c == '\x7F';
	switch (_body) {
	case body_state::chunk_size_first:
		_body_left = hex_value(c);
		  _framing = 0U;
		     _body = body_state::chunk_size;
		return _body_left < 16U ? 0U : 400U;
	case body_state::chunk_size:
		if (hex_value(c) < 16U) {
			if (_body_left > MAX_U64 >> 4U || ++_framing > MAX_CHUNK_LINE)
				return 400U;
			_body_left = _body_left << 4U | hex_value(c);
			return 0U;
		}
		_body = c == ';' ? body_state::chunk_extension : body_state::chunk_size_lf;
		return c == ';' || c == '\r' ? 0U : 400U;
	case body_state::chunk_extension:
		if (c == '\r')
			_body = body_state::chunk_size_lf;
		else if (control || ++_framing > MAX_CHUNK_LINE)
			return 400U;
		return 0U;
	case body_state::chunk_size_lf:
		if (c != '\n')
			return 400U;
		if (_body_left > _max_body - _body_total)
			return 413U;
		_body_total += _body_left;
		_framing = 0U;
		   _body = _body_left == 0U ? body_state::trailer_first : body_state::chunk_data;
		return 0U;
	case body_state::chunk_data_cr:
		_body = body_state::chunk_data_lf;
		return c == '\r' ? 0U : 400U;
	case body_state::chunk_data_lf:
		_body = body_state::chunk_size_first;
		return c == '\n' ? 0U : 400U;
	case body_state::trailer_first:
		_body = c == '\r' ? body_state::last_lf : body_state::trailer_line;
		return c == '\r' || ca::http::impl::TOKEN_BYTES[c] != '\0' ? 0U : 400U;
	case body_state::trailer_line:
		if (c == '\r')
			_body = body_state::trailer_lf;
		else if (control)
			return 400U;
		return ++_framing > _max_head ? 431U : 0U;
	case body_state::trailer_lf:
		_body = body_state::trailer_first;
		return c == '\n' ? 0U : 400U;
	case body_state::last_lf:
		_body = body_state::done;
		return c == '\n' ? 0U : 400U;
	case body_state::fixed:
	case body_state::chunk_data:
	case body_state::done:
		break;
	}
	return 400U;
}

auto ca::http::impl::h1_core::_end_exchange(void) noexcept -> void {

	        _exchange = false;
	    _end_reported = false;
	   _blank_skipped = false;
	_expects_continue = false;
	  _body_abandoned = false;
	           _muted = false;
	            _body = body_state::done;
	        _response = response_state::waiting;
	          _pinned = 0U;
	      _unconsumed = 0U;
	         _scanned = _at;
	            _line = _at;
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
	head_writer out{_output + _output_end, _output + _output_size - FINAL_CHUNK, true};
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
	(void)this->_reserve_output(count + CHUNK_FRAME + FINAL_CHUNK);
	char size[18];
	ca::usz first = 16U;
	size[16] = '\r';
	size[17] = '\n';
	for (ca::usz left = count; left != 0U; left >>= 4U)
		size[--first] = "0123456789abcdef"[left & 0xFU];
	this->_append(ca::sv::str{size + first, 18U - first});
	this->_append(text);
	this->_append("\r\n");
	return count;
}

[[nodiscard]] auto ca::http::impl::h1_core::finish(const ca::u64 stream) noexcept -> ca::result<void> {

	if (!_exchange || stream != _stream) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	if (_response == response_state::waiting || _response == response_state::done || (_response == response_state::fixed && !_muted && _response_left != 0U)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	if (_response == response_state::chunked && !_muted) {
		(void)this->_reserve_output(FINAL_CHUNK);
		this->_append("0\r\n\r\n");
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
	head_writer out{_output + _output_end, _output + _output_size, true};
	out.put_status(status);
	out.put("content-length: 0\r\nconnection: close\r\n\r\n");
	if (out._fits)
		_output_end = static_cast<ca::usz>(out._at - _output);
}
