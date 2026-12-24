#include "1-primitives/memory/compare_bytes.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/memory/move_bytes.hpp"
#include "1-primitives/numeric/align_up.hpp"
#include "1-primitives/numeric/max.hpp"
#include "1-primitives/numeric/min.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/http/fields.hpp"
#include "5-collections/http/impl/h2_core.hpp"
#include "5-collections/http/impl/h2_head.hpp"
#include "5-collections/http/refuse.hpp"
#include "5-collections/http/version.hpp"


namespace {

	using ca::http::impl::h2_error;
	using ca::http::impl::h2_frame;

	constexpr ca::byte END_STREAM = 0x01U;
	constexpr ca::byte ACK = 0x01U;
	constexpr ca::byte END_HEADERS = 0x04U;
	constexpr ca::byte PADDED = 0x08U;
	constexpr ca::byte PRIORITY = 0x20U;

	constexpr ca::i64 MAX_WINDOW = 0x7FFFFFFF;
	constexpr ca::i64 FIRST_WINDOW = 65535;
	constexpr ca::i64 CONNECTION_WINDOW = 1048576;

	/* Streams a peer may waste, beyond as many as it lets be answered. */
	constexpr ca::u32 MAX_RESETS = 200U;

	/* Frames that ask nothing useful a peer may send between two requests. */
	constexpr ca::u32 MAX_CHATTER = 10000U;

	[[nodiscard]] auto number_at(const ca::byte* const at, const ca::usz size) noexcept -> ca::u32 {

		ca::u32 value = 0U;
		for (ca::usz i = 0U; i < size; ++i)
			value = value << 8U | at[i];
		return value;
	}

	/* Takes the padding off content; false when there is more of it than content. */
	[[nodiscard]] auto unpad(const ca::byte flags, ca::span<const ca::byte>& content) noexcept -> bool {

		if ((flags & PADDED) == 0U)
			return true;
		if (content.empty() || content[0U] >= content.size())
			return false;
		content = content.without_prefix(1U).prefix(content.size() - 1U - content[0U]);
		return true;
	}

	[[nodiscard]] auto event_of(const ca::http::event_kind kind, const ca::http::impl::h2_stream& stream) noexcept -> ca::http::event {
		return ca::http::event{kind, stream._id, stream._request, ca::span<const ca::byte>{}};
	}

} // namespace


// -- LIFECYCLE --------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::h2_core::own_memory(const ca::http::engine_limits& limits) noexcept -> ca::usz {
	return limits.max_streams * sizeof(ca::http::impl::h2_stream*) + limits.max_head + ca::max(limits.input_buffer, ca::http::impl::H2_HEADER + ca::http::impl::H2_MAX_FRAME);
}

ca::http::impl::h2_core::h2_core(void* const own, ca::http::field* const fields, char* const text, char* const output, const ca::http::engine_limits& limits, const ca::http::impl::stream_memory& memory) noexcept
: _memory{memory}, _limits{limits}, _streams{static_cast<ca::http::impl::h2_stream**>(own)}, _fields{fields}, _text{text}, _input{static_cast<ca::byte*>(own) + limits.max_streams * sizeof(ca::http::impl::h2_stream*)}, _output{reinterpret_cast<ca::byte*>(output)}, _input_size{self::own_memory(limits) - limits.max_streams * sizeof(ca::http::impl::h2_stream*)}, _count{0U}, _block_end{0U}, _at{0U}, _end{0U}, _output_at{0U}, _output_end{0U}, _credit{CONNECTION_WINDOW}, _window{FIRST_WINDOW}, _initial_window{FIRST_WINDOW}, _end_due{nullptr}, _continue_due{nullptr}, _preface{ca::http::impl::H2_PREFACE_SIZE}, _last_id{0U}, _block_id{0U}, _resets{0U}, _chatter{0U}, _block_ends{false}, _gathering{false}, _greeted{false}, _last{false}, _failed{false}, _ended{false}, _goaway_due{false}, _decoder{} {

	this->_put_frame(h2_frame::settings, 0U, 0U, 18U);
	this->_put_number(3U, 2U);
	this->_put_number(static_cast<ca::u32>(limits.max_streams), 4U);
	this->_put_number(4U, 2U);
	this->_put_number(static_cast<ca::u32>(limits.stream_buffer), 4U);
	this->_put_number(6U, 2U);
	this->_put_number(static_cast<ca::u32>(limits.max_head), 4U);
	this->_put_window(0U, static_cast<ca::u32>(CONNECTION_WINDOW - FIRST_WINDOW));
}


// -- ACCESSORS --------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::h2_core::find(const ca::u64 id) const noexcept -> ca::http::impl::h2_stream* {

	for (ca::usz i = _count; i != 0U; --i)
		if (_streams[i - 1U]->_id == id)
			return _streams[i - 1U];
	return nullptr;
}

/* The exchange id, or null when it is over too. */
[[nodiscard]] auto ca::http::impl::h2_core::_live(const ca::u64 id) const noexcept -> ca::http::impl::h2_stream* {

	ca::http::impl::h2_stream* const found = this->find(id);
	return found == nullptr || found->_over || _failed ? nullptr : found;
}

[[nodiscard]] auto ca::http::impl::h2_core::waits_for(void) const noexcept -> ca::http::impl::h1_wait {

	if (_gathering || _preface != 0U || !_greeted)
		return ca::http::impl::h1_wait::head;
	if (_count == 0U)
		return _at == _end ? ca::http::impl::h1_wait::request : ca::http::impl::h1_wait::head;
	for (ca::usz i = 0U; i < _count; ++i)
		if (!_streams[i]->_ended && _streams[i]->_credit > 0)
			return ca::http::impl::h1_wait::body;
	return ca::http::impl::h1_wait::response;
}

[[nodiscard]] auto ca::http::impl::h2_core::wants_input(void) const noexcept -> bool {
	return !_ended && !_failed && !(_last && _count == 0U) && _end - _at + _block_end < _input_size;
}

[[nodiscard]] auto ca::http::impl::h2_core::response_begun(const ca::u64 id) const noexcept -> bool {

	const ca::http::impl::h2_stream* const s = this->find(id);
	return s != nullptr && s->_begun;
}

[[nodiscard]] auto ca::http::impl::h2_core::response_done(const ca::u64 id) const noexcept -> bool {

	const ca::http::impl::h2_stream* const s = this->find(id);
	return s != nullptr && s->_done;
}

[[nodiscard]] auto ca::http::impl::h2_core::is_over(const ca::u64 id) const noexcept -> bool {

	const ca::http::impl::h2_stream* const s = this->find(id);
	return s == nullptr || s->_over;
}

[[nodiscard]] auto ca::http::impl::h2_core::is_waiting(const ca::u64 id) const noexcept -> bool {

	const ca::http::impl::h2_stream* const s = this->find(id);
	return s != nullptr && !s->_done && (s->_head != nullptr || s->_finishing);
}


// -- INPUT ------------------------------------------------------------------

/* Input holds the header block being gathered, then frames not taken yet. */
[[nodiscard]] auto ca::http::impl::h2_core::input_window(void) noexcept -> ca::span<char> {

	if (!this->wants_input())
		return ca::span<char>{};
	if (_at != _block_end && (_at == _end || _input_size - _end < _input_size / 2U)) {
		ca::move_bytes(_input + _block_end, _input + _at, _end - _at);
		_end -= _at - _block_end;
		 _at = _block_end;
	}
	return ca::span<char>{reinterpret_cast<char*>(_input) + _end, _input_size - _end};
}

[[nodiscard]] auto ca::http::impl::h2_core::next_event(void) noexcept -> ca::result<ca::optional<ca::http::event>> {

	if (_failed)
		return ca::http::refuse(400U);
	this->_pump();
	if (_continue_due != nullptr && this->_reserve_output(RESERVE)) {
		if (!_continue_due->_begun && !_continue_due->_over && !_continue_due->_ended) {
			this->_put_frame(h2_frame::headers, END_HEADERS, _continue_due->_id, 6U);
			this->_put_number(0x20080331U, 4U);
			this->_put_number(0x3030U, 2U);
		}
		_continue_due = nullptr;
	}

	bool taken = true;
	while (taken) {
		if (_end_due != nullptr) {
			const ca::http::impl::h2_stream& ended = *_end_due;
			_end_due = nullptr;
			if (!ended._done && !ended._over)
				return event{event_of(ca::http::event_kind::end, ended)};
		}
		if ((_last && _count == 0U) || this->_free_output() < ca::max(RESERVE, _limits.output_buffer / 2U))
			return event{};
		event made{};
		const h2_error why = this->_take_frame(made, taken);
		if (why != h2_error::none) {
			this->_fail(why);
			return ca::http::refuse(why == h2_error::enhance_your_calm ? 429U : 400U);
		}
		if (made.has_value())
			return made;
	}
	if (!_ended)
		return event{};
	_last = true;
	for (ca::usz i = 0U; i < _count; ++i) {
		ca::http::impl::h2_stream& s = *_streams[i];
		if (s._ended || s._over || s._done)
			continue;
		s._over = true;
		return event{event_of(ca::http::event_kind::cancelled, s)};
	}
	return event{};
}

[[nodiscard]] auto ca::http::impl::h2_core::consume(const ca::u64 id, const ca::usz count) noexcept -> ca::result<void> {

	ca::http::impl::h2_stream* const s = this->_live(id);
	if (s == nullptr) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	if (count > s->_unconsumed) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	s->_unconsumed -= count;
	if (s->_unconsumed == 0U)
		s->_end = 0U;
	this->_grant(*s);
	return ca::result<void>{};
}

/* Lets the peer send what the body buffer has room for, once that is worth a frame. */
auto ca::http::impl::h2_core::_grant(ca::http::impl::h2_stream& stream) noexcept -> void {

	const ca::i64 room = static_cast<ca::i64>(stream._capacity - stream._end) - stream._credit;
	if (stream._ended || room <= 0 || (stream._credit != 0 && room < static_cast<ca::i64>(stream._capacity / 2U)))
		return;
	if (!this->_reserve_output(RESERVE))
		return;
	stream._credit += room;
	this->_put_window(stream._id, static_cast<ca::u32>(room));
}


// -- FRAMES -----------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::h2_core::_take_preface(bool& taken) noexcept -> h2_error {

	const ca::usz count = ca::min(_preface, _end - _at);
	const char* const expected = ca::http::impl::H2_PREFACE + ca::http::impl::H2_PREFACE_SIZE - _preface;
	if (ca::compare_bytes(reinterpret_cast<const char*>(_input) + _at, expected, count) != 0)
		return h2_error::protocol;
	     _at += count;
	_preface -= count;
	taken = _preface == 0U;
	return h2_error::none;
}

/* Takes the next frame when it is there whole. */
[[nodiscard]] auto ca::http::impl::h2_core::_take_frame(event& made, bool& taken) noexcept -> h2_error {

	if (_preface != 0U)
		return this->_take_preface(taken);
	taken = false;
	if (_end - _at < ca::http::impl::H2_HEADER)
		return h2_error::none;
	const ca::byte* const header = _input + _at;
	const ca::usz size = number_at(header, 3U);
	const h2_frame type = static_cast<h2_frame>(header[3]);
	const ca::byte flags = header[4];
	const ca::u32 id = number_at(header + 5U, 4U) & 0x7FFFFFFFU;
	if (size > ca::http::impl::H2_MAX_FRAME)
		return h2_error::frame_size;
	if (_gathering ? type != h2_frame::continuation || id != _block_id : type == h2_frame::continuation)
		return h2_error::protocol;
	if (!_greeted && (type != h2_frame::settings || (flags & ACK) != 0U))
		return h2_error::protocol;
	if (_end - _at < ca::http::impl::H2_HEADER + size)
		return h2_error::none;
	taken = true;
	  _at += ca::http::impl::H2_HEADER + size;
	const ca::span<const ca::byte> content{header + ca::http::impl::H2_HEADER, size};
	if (_chatter > MAX_CHATTER || _resets > MAX_RESETS)
		return h2_error::enhance_your_calm;

	const bool on_stream = type == h2_frame::data || type == h2_frame::headers || type == h2_frame::priority || type == h2_frame::rst_stream || type == h2_frame::continuation;
	const bool on_connection = type == h2_frame::settings || type == h2_frame::ping || type == h2_frame::goaway;
	if ((on_stream && id == 0U) || (on_connection && id != 0U))
		return h2_error::protocol;
	const bool idle = id > _last_id || id % 2U == 0U;
	switch (type) {
	case h2_frame::data:
		return idle ? h2_error::protocol : this->_take_data(id, flags, content, made);
	case h2_frame::headers:
		return this->_take_headers(id, flags, content, made);
	case h2_frame::continuation:
		++_chatter;
		return this->_gather(flags, content, made);
	case h2_frame::priority:
		++_chatter;
		return size == 5U ? h2_error::none : h2_error::frame_size;
	case h2_frame::rst_stream:
		if (size != 4U)
			return h2_error::frame_size;
		if (idle)
			return h2_error::protocol;
		this->_take_reset(id, made);
		return h2_error::none;
	case h2_frame::settings:
		++_chatter;
		return this->_take_settings(flags, content);
	case h2_frame::ping:
		++_chatter;
		if (size != 8U)
			return h2_error::frame_size;
		if ((flags & ACK) != 0U)
			return h2_error::none;
		this->_put_frame(h2_frame::ping, ACK, 0U, 8U);
		ca::copy_bytes(_output + _output_end, content.data(), 8U);
		_output_end += 8U;
		return h2_error::none;
	case h2_frame::goaway:
		_last = true;
		return size >= 8U ? h2_error::none : h2_error::frame_size;
	case h2_frame::window_update:
		if (size != 4U)
			return h2_error::frame_size;
		return id != 0U && idle ? h2_error::protocol : this->_take_window(id, number_at(content.data(), 4U) & 0x7FFFFFFFU, made);
	case h2_frame::push_promise:
		return h2_error::protocol;
	}
	++_chatter;
	return h2_error::none;
}

[[nodiscard]] auto ca::http::impl::h2_core::_take_data(const ca::u32 id, const ca::byte flags, ca::span<const ca::byte> content, event& made) noexcept -> h2_error {

	const ca::i64 whole = static_cast<ca::i64>(content.size());
	if (whole > _credit)
		return h2_error::flow_control;
	_credit -= whole;
	if (_credit < CONNECTION_WINDOW / 2) {
		this->_put_window(0U, static_cast<ca::u32>(CONNECTION_WINDOW - _credit));
		_credit = CONNECTION_WINDOW;
	}
	if (!unpad(flags, content))
		return h2_error::protocol;
	const bool ends = (flags & END_STREAM) != 0U;
	if (content.empty() && !ends)
		++_chatter;

	ca::http::impl::h2_stream* const s = this->find(id);
	if (s == nullptr || s->_over || s->_done) {
		++_chatter;
		return h2_error::none;
	}
	if (s->_ended || whole > s->_credit) {
		this->_break(*s, s->_ended ? h2_error::stream_closed : h2_error::flow_control, made);
		return h2_error::none;
	}
	  s->_credit -= whole;
	s->_received += content.size();
	if (s->_request._content_length.has_value() && s->_received > *s->_request._content_length) {
		this->_break(*s, h2_error::protocol, made);
		return h2_error::none;
	}
	if (s->_received > _limits.max_body) {
		this->_refuse(*s, 413U, made);
		return h2_error::none;
	}
	if (ends && !this->_end_request(*s, made))
		return h2_error::none;
	if (content.empty()) {
		this->_grant(*s);
		return h2_error::none;
	}
	char* const at = s->_body + s->_end;
	ca::copy_bytes(at, content.data(), content.size());
	       s->_end += content.size();
	s->_unconsumed += content.size();
	made = event{ca::http::event{ca::http::event_kind::body, id, s->_request, ca::span<const char>{at, content.size()}.bytes()}};
	return h2_error::none;
}

/* The request is whole: its end is the next event. False when it is not what it announced. */
[[nodiscard]] auto ca::http::impl::h2_core::_end_request(ca::http::impl::h2_stream& stream, event& made) noexcept -> bool {

	if (stream._request._content_length.value_or(stream._received) != stream._received) {
		this->_break(stream, h2_error::protocol, made);
		return false;
	}
	stream._ended = true;
	     _end_due = &stream;
	return true;
}

[[nodiscard]] auto ca::http::impl::h2_core::_take_headers(const ca::u32 id, const ca::byte flags, ca::span<const ca::byte> content, event& made) noexcept -> h2_error {

	if (id % 2U == 0U || !unpad(flags, content))
		return h2_error::protocol;
	if ((flags & PRIORITY) != 0U) {
		if (content.size() < 5U)
			return h2_error::protocol;
		content = content.without_prefix(5U);
	}
	  _block_id = id;
	_block_ends = (flags & END_STREAM) != 0U;
	 _block_end = 0U;
	return this->_gather(flags, content, made);
}

/* Header blocks are gathered at the front of the input, where there is always room: they come from
   behind it. */
[[nodiscard]] auto ca::http::impl::h2_core::_gather(const ca::byte flags, const ca::span<const ca::byte> content, event& made) noexcept -> h2_error {

	if (content.size() > _limits.max_head - ca::min(_block_end, _limits.max_head) && _gathering)
		return h2_error::enhance_your_calm;
	ca::move_bytes(_input + _block_end, content.data(), content.size());
	_block_end += content.size();
	_gathering = (flags & END_HEADERS) == 0U;
	if (_gathering)
		return _block_end > _limits.max_head ? h2_error::enhance_your_calm : h2_error::none;
	const h2_error why = this->_take_block(made);
	_block_end = 0U;
	return why;
}

/* Every block is decoded, wanted or not: later ones depend on it. */
[[nodiscard]] auto ca::http::impl::h2_core::_take_block(event& made) noexcept -> h2_error {

	ca::http::impl::field_list list{_fields, _text, _limits.max_fields, _limits.max_head, 0U, 0U, 0U, false};
	if (!_decoder.decode(ca::span<const ca::byte>{_input, _block_end}, list))
		return h2_error::compression;
	ca::http::impl::h2_stream* const known = this->find(_block_id);
	if (known != nullptr)
		return this->_take_trailers(*known, list, made);
	if (_block_id <= _last_id || _last) {
		++_chatter;
		return h2_error::none;
	}

	_last_id = _block_id;
	_chatter = 0U;
	if (_count == _limits.max_streams) {
		++_resets;
		this->_put_reset(_block_id, h2_error::refused_stream);
		return h2_error::none;
	}
	ca::http::impl::h2_head head{};
	ca::u32 refusal = list._too_large ? 431U : ca::http::impl::read_h2_head(ca::borrowed_slice<const ca::http::field>{_fields, list._count}, head);
	if (refusal == 0U && _block_ends && head._length.value_or(0U) != 0U)
		refusal = ca::http::impl::MALFORMED;
	if (refusal == 0U && head._length.value_or(0U) > _limits.max_body)
		refusal = 413U;
	if (refusal == ca::http::impl::MALFORMED) {
		++_resets;
		this->_put_reset(_block_id, h2_error::protocol);
		return h2_error::none;
	}
	if (refusal != 0U) {
		++_resets;
		this->_put_status(_block_id, refusal, _block_ends);
		return h2_error::none;
	}
	ca::http::impl::h2_stream* const opened = this->_open(_block_id, list);
	if (opened == nullptr) {
		this->_put_reset(_block_id, h2_error::refused_stream);
		return h2_error::none;
	}
	if (_block_ends)
		_end_due = opened;
	else if (head._expects)
		_continue_due = opened;
	made = event{event_of(ca::http::event_kind::request, *opened)};
	return h2_error::none;
}

/* Makes the exchange of a request read_h2_head took; null without memory. */
[[nodiscard]] auto ca::http::impl::h2_core::_open(const ca::u32 id, const ca::http::impl::field_list& list) noexcept -> ca::http::impl::h2_stream* {

	const ca::borrowed_slice<const ca::http::field> all{_fields, list._count};
	ca::http::impl::h2_head head{};
	(void)ca::http::impl::read_h2_head(all, head);
	ca::usz extra = sizeof(ca::http::impl::h2_stream);
	(void)ca::align_up(extra, _memory._alignment);
	ca::usz fields = extra + _memory._extra;
	(void)ca::align_up(fields, alignof(ca::http::field));
	const ca::usz text = fields + head._listed * sizeof(ca::http::field);
	const ca::usz body = text + head._bytes + head._method.size() + head._target.size() + head._authority.size();
	const ca::usz capacity = _block_ends ? 0U : _limits.stream_buffer;
	char* const block = static_cast<char*>(_memory._allocate(_memory._context, body + capacity));
	if (block == nullptr) [[unlikely]]
		return nullptr;

	ca::http::impl::h2_stream* const s = reinterpret_cast<ca::http::impl::h2_stream*>(block);
	ca::construct_at(s);
	      s->_id = id;
	    s->_size = body + capacity;
	   s->_extra = block + extra;
	    s->_body = block + body;
	s->_capacity = capacity;
	  s->_credit = static_cast<ca::i64>(capacity);
	  s->_window = _initial_window;
	   s->_ended = _block_ends;

	ca::http::field* const listed = reinterpret_cast<ca::http::field*>(block + fields);
	for (ca::usz i = 0U; i < head._listed; ++i)
		ca::construct_at(listed + i);
	char* at = ca::http::impl::copy_fields(all, head, listed, block + text);
	ca::http::request& r = s->_request;
	        r._method = ca::http::impl::copy_text(head._method, at);
	     r._authority = ca::http::impl::copy_text(head._authority, at);
	        r._fields = ca::http::fields{ca::borrowed_slice<const ca::http::field>{listed, head._listed}};
	r._content_length = head._length;
	       r._version = ca::http::version::http_2;
	const ca::sv::str target = ca::http::impl::copy_text(head._target, at);
	const ca::optional<ca::usz> mark = target.find('?');

	 r._path = mark ? target.prefix(*mark) : target;
	r._query = mark ? target.without_prefix(*mark + 1U) : ca::sv::str{};

	_streams[_count++] = s;
	return s;
}

[[nodiscard]] auto ca::http::impl::h2_core::_take_trailers(ca::http::impl::h2_stream& stream, const ca::http::impl::field_list& list, event& made) noexcept -> h2_error {

	if (stream._over || stream._done)
		return h2_error::none;
	if (stream._ended)
		return h2_error::stream_closed;
	if (!_block_ends || list._too_large || !ca::http::impl::are_trailers(ca::borrowed_slice<const ca::http::field>{_fields, list._count}))
		this->_break(stream, h2_error::protocol, made);
	else if (this->_end_request(stream, made)) {
		_end_due = nullptr;
		    made = event{event_of(ca::http::event_kind::end, stream)};
	}
	return h2_error::none;
}

auto ca::http::impl::h2_core::_take_reset(const ca::u32 id, event& made) noexcept -> void {

	ca::http::impl::h2_stream* const s = this->find(id);
	if (s == nullptr || s->_over || s->_done) {
		++_chatter;
		return;
	}
	++_resets;
	s->_over = true;
	    made = event{event_of(ca::http::event_kind::cancelled, *s)};
}

[[nodiscard]] auto ca::http::impl::h2_core::_take_settings(const ca::byte flags, const ca::span<const ca::byte> content) noexcept -> h2_error {

	if ((flags & ACK) != 0U)
		return content.empty() ? h2_error::none : h2_error::frame_size;
	if (content.size() % 6U != 0U)
		return h2_error::frame_size;
	_greeted = true;
	for (ca::usz at = 0U; at < content.size(); at += 6U) {
		const ca::u32 name = number_at(content.data() + at, 2U);
		const ca::i64 value = number_at(content.data() + at + 2U, 4U);
		if ((name == 2U && value > 1) || (name == 5U && (value < 16384 || value > 16777215)))
			return h2_error::protocol;
		if (name != 4U)
			continue;
		if (value > MAX_WINDOW)
			return h2_error::flow_control;
		for (ca::usz i = 0U; i < _count; ++i) {
			_streams[i]->_window += value - _initial_window;
			if (_streams[i]->_window > MAX_WINDOW)
				return h2_error::flow_control;
		}
		_initial_window = value;
	}
	this->_put_frame(h2_frame::settings, ACK, 0U, 0U);
	return h2_error::none;
}

[[nodiscard]] auto ca::http::impl::h2_core::_take_window(const ca::u32 id, const ca::u32 count, event& made) noexcept -> h2_error {

	if (id == 0U) {
		_window += count;
		if (count == 0U)
			return h2_error::protocol;
		return _window > MAX_WINDOW ? h2_error::flow_control : h2_error::none;
	}
	ca::http::impl::h2_stream* const s = this->find(id);
	if (s == nullptr || s->_over || s->_done)
		return h2_error::none;
	s->_window += count;
	if (count == 0U || s->_window > MAX_WINDOW)
		this->_break(*s, count == 0U ? h2_error::protocol : h2_error::flow_control, made);
	return h2_error::none;
}


// -- ENDING -----------------------------------------------------------------

/* Ends an exchange whose peer broke the protocol, without harm to the others. */
auto ca::http::impl::h2_core::_break(ca::http::impl::h2_stream& stream, const h2_error why, event& made) noexcept -> void {

	++_resets;
	this->_put_reset(stream._id, why);
	stream._over = true;
	        made = event{event_of(ca::http::event_kind::refused, stream)};
}

/* Ends an exchange with an answer, when it had none. */
auto ca::http::impl::h2_core::_refuse(ca::http::impl::h2_stream& stream, const ca::u32 status, event& made) noexcept -> void {

	if (stream._begun) {
		this->_break(stream, h2_error::cancel, made);
		return;
	}
	++_resets;
	this->_put_status(stream._id, status, stream._ended);
	stream._over = true;
	        made = event{event_of(ca::http::event_kind::refused, stream)};
}

auto ca::http::impl::h2_core::_fail(const h2_error why) noexcept -> void {

	_failed = true;
	if (this->_reserve_output(ca::http::impl::H2_HEADER + 8U))
		this->_put_goaway(why);
}

auto ca::http::impl::h2_core::close_after(void) noexcept -> void {

	if (_last || _failed)
		return;
	      _last = true;
	_goaway_due = true;
	this->_pump();
}

auto ca::http::impl::h2_core::refuse(const ca::u32 status) noexcept -> void {

	if (_failed)
		return;
	const bool between = this->waits_for() == ca::http::impl::h1_wait::head;
	for (ca::usz i = 0U; i < _count; ++i) {
		ca::http::impl::h2_stream& s = *_streams[i];
		if (s._ended || s._over || s._done || !this->_reserve_output(RESERVE))
			continue;
		if (s._begun)
			this->_put_reset(s._id, h2_error::cancel);
		else
			this->_put_status(s._id, status, false);
		s._over = true;
	}
	if (between)
		this->_fail(h2_error::none);
}

[[nodiscard]] auto ca::http::impl::h2_core::reset(const ca::u64 id) noexcept -> bool {

	ca::http::impl::h2_stream* const s = this->_live(id);
	if (s == nullptr)
		return true;
	if (!this->_reserve_output(RESERVE))
		return false;
	this->_put_reset(s->_id, h2_error::internal);
	s->_over = true;
	return true;
}

auto ca::http::impl::h2_core::release(const ca::u64 id) noexcept -> void {
	for (ca::usz i = 0U; i < _count; ++i) {
		ca::http::impl::h2_stream* const s = _streams[i];
		if (s->_id != id)
			continue;
		if (s->_done && _resets != 0U)
			--_resets;
		if (_end_due == s)
			_end_due = nullptr;
		if (_continue_due == s)
			_continue_due = nullptr;
		if (s->_head != nullptr)
			_memory._deallocate(_memory._context, s->_head, s->_head_room);
		const ca::usz size = s->_size;
		ca::destroy_at(s);
		_memory._deallocate(_memory._context, s, size);
		_streams[i] = _streams[--_count];
		return;
	}
}

auto ca::http::impl::h2_core::release_finished(void) noexcept -> void {
	for (ca::usz i = _count; i != 0U; --i)
		if (_streams[i - 1U]->_over || _streams[i - 1U]->_done)
			this->release(_streams[i - 1U]->_id);
}

auto ca::http::impl::h2_core::release_all(void) noexcept -> void {
	while (_count != 0U)
		this->release(_streams[0]->_id);
}
