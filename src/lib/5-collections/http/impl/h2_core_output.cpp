#include "1-primitives/limits.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/move_bytes.hpp"
#include "1-primitives/numeric/max.hpp"
#include "1-primitives/numeric/min.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/http/impl/h2_core.hpp"
#include "5-collections/http/impl/head_rules.hpp"
#include "5-collections/http/impl/hpack_writer.hpp"
#include "5-collections/http/impl/same_name.hpp"


namespace {

	using ca::http::impl::h2_error;
	using ca::http::impl::h2_frame;
	using ca::http::impl::hpack_writer;

	constexpr ca::byte END_STREAM = 0x01U;
	constexpr ca::byte END_HEADERS = 0x04U;
	constexpr ca::usz DECIMAL_DIGITS = 20U;

	/* What ends a response at most: an empty DATA frame and a RST_STREAM. */
	constexpr ca::usz CLOSING = 2U * ca::http::impl::H2_HEADER + 4U;

	auto put_header(ca::byte* const at, const h2_frame type, const ca::byte flags, const ca::u32 id, const ca::usz size) noexcept -> void {

		for (ca::usz i = 0U; i < 3U; ++i)
			at[i] = static_cast<ca::byte>(size >> 8U * (2U - i));
		at[3] = static_cast<ca::byte>(type);
		at[4] = flags;
		for (ca::usz i = 0U; i < 4U; ++i)
			at[5U + i] = static_cast<ca::byte>(id >> 8U * (3U - i));
	}

	/* The bytes a response head takes at most, its frame's header included. */
	[[nodiscard]] auto head_bound(const ca::borrowed_slice<const ca::http::field> fields, const ca::sv::str date) noexcept -> ca::usz {

		ca::usz size = ca::http::impl::H2_HEADER + 4U * hpack_writer::OVERHEAD + date.size() + DECIMAL_DIGITS;
		for (const ca::http::field& f : fields)
			size += f.name().size() + f.value().size() + hpack_writer::OVERHEAD;
		return size;
	}

} // namespace


// -- FRAMES -----------------------------------------------------------------

/* Makes count bytes of room at _output_end, moving what waits when it takes that. */
[[nodiscard]] auto ca::http::impl::h2_core::_reserve_output(const ca::usz count) noexcept -> bool {

	if (_limits.output_buffer - _output_end >= count)
		return true;
	if (this->_free_output() < count)
		return false;
	ca::move_bytes(_output, _output + _output_at, _output_end - _output_at);
	_output_end -= _output_at;
	 _output_at = 0U;
	return true;
}

auto ca::http::impl::h2_core::sent(const ca::usz count) noexcept -> void {

	_output_at += count;
	if (_output_at == _output_end) {
		 _output_at = 0U;
		_output_end = 0U;
	}
}

/* The header of a frame, its content of size bytes to be written after. */
auto ca::http::impl::h2_core::_put_frame(const h2_frame type, const ca::byte flags, const ca::u32 id, const ca::usz size) noexcept -> void {

	(void)this->_reserve_output(ca::http::impl::H2_HEADER + size);
	put_header(_output + _output_end, type, flags, id, size);
	_output_end += ca::http::impl::H2_HEADER;
}

auto ca::http::impl::h2_core::_put_number(const ca::u32 value, const ca::usz size) noexcept -> void {

	for (ca::usz i = 0U; i < size; ++i)
		_output[_output_end + i] = static_cast<ca::byte>(value >> 8U * (size - 1U - i));
	_output_end += size;
}

auto ca::http::impl::h2_core::_put_reset(const ca::u32 id, const h2_error why) noexcept -> void {

	this->_put_frame(h2_frame::rst_stream, 0U, id, 4U);
	this->_put_number(static_cast<ca::u32>(why), 4U);
}

auto ca::http::impl::h2_core::_put_window(const ca::u32 id, const ca::u32 count) noexcept -> void {

	this->_put_frame(h2_frame::window_update, 0U, id, 4U);
	this->_put_number(count, 4U);
}

auto ca::http::impl::h2_core::_put_goaway(const h2_error why) noexcept -> void {

	this->_put_frame(h2_frame::goaway, 0U, 0U, 8U);
	this->_put_number(_last_id, 4U);
	this->_put_number(static_cast<ca::u32>(why), 4U);
}

/* A whole response of the engine's own; ends says whether the request came whole. */
auto ca::http::impl::h2_core::_put_status(const ca::u32 id, const ca::u32 status, const bool ends) noexcept -> void {

	ca::byte block[2U * hpack_writer::OVERHEAD];
	hpack_writer writer{block};
	writer.put_status(status);
	const ca::usz size = static_cast<ca::usz>(writer._at - block);
	this->_put_frame(h2_frame::headers, END_HEADERS | END_STREAM, id, size);
	ca::copy_bytes(_output + _output_end, block, size);
	_output_end += size;
	if (!ends)
		this->_put_reset(id, h2_error::none);
}

/* Writes what waited for room. */
auto ca::http::impl::h2_core::_pump(void) noexcept -> void {

	if (_goaway_due && this->_reserve_output(RESERVE)) {
		_goaway_due = false;
		this->_put_goaway(h2_error::none);
	}
	for (ca::usz i = 0U; i < _count; ++i) {
		ca::http::impl::h2_stream& s = *_streams[i];
		if (s._over)
			continue;
		this->_grant(s);
		this->_try_head(s);
		this->_try_finish(s);
	}
}

auto ca::http::impl::h2_core::_try_head(ca::http::impl::h2_stream& stream) noexcept -> void {

	if (stream._head == nullptr || !this->_reserve_output(stream._head_size + ca::min(RESERVE, _limits.output_buffer - stream._head_size)))
		return;
	ca::copy_bytes(_output + _output_end, stream._head, stream._head_size);
	_output_end += stream._head_size;
	_memory._deallocate(_memory._context, stream._head, stream._head_room);
	stream._head = nullptr;
}

/* The peer of a response that ended before the request is told to send no more of it. */
auto ca::http::impl::h2_core::_try_finish(ca::http::impl::h2_stream& stream) noexcept -> void {

	if (!stream._finishing || stream._done || stream._head != nullptr || !this->_reserve_output(CLOSING + RESERVE))
		return;
	if (!stream._end_sent)
		this->_put_frame(h2_frame::data, END_STREAM, stream._id, 0U);
	if (!stream._ended)
		this->_put_reset(stream._id, h2_error::none);
	stream._end_sent = true;
	    stream._done = true;
}


// -- RESPONSE ---------------------------------------------------------------

[[nodiscard]] auto ca::http::impl::h2_core::sendable(const ca::u64 id) const noexcept -> ca::usz {

	const ca::http::impl::h2_stream* const s = this->_live(id);
	if (s == nullptr || !s->_begun || s->_finishing)
		return 0U;
	if (s->_muted)
		return ca::limits<ca::usz>::max();
	const ca::usz room = this->_free_output();
	const ca::i64 window = ca::min(s->_window, _window);
	if (s->_head != nullptr || room <= RESERVE + ca::http::impl::H2_HEADER || window <= 0)
		return 0U;
	return ca::min(room - RESERVE - ca::http::impl::H2_HEADER, static_cast<ca::usz>(window));
}

[[nodiscard]] auto ca::http::impl::h2_core::begin(const ca::u64 id, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::optional<ca::u64> length, const ca::sv::str date) noexcept -> ca::result<void> {

	ca::http::impl::h2_stream* const s = this->_live(id);
	if (s == nullptr) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	const bool bodyless = status == 204U || status == 304U;
	if (s->_begun || status < 200U || status > 999U || (status == 204U && length.value_or(0U) != 0U)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	bool dated = date.empty();
	for (const ca::http::field& f : fields) {
		if (!ca::http::impl::is_response_field(f)) [[unlikely]]
			return ca::failure{ca::errc::invalid_argument};
		dated = dated || ca::http::impl::same_name(f.name(), "date");
	}
	const ca::usz bound = head_bound(fields, date);
	if (bound > ca::min(_limits.output_buffer, ca::http::impl::H2_MAX_FRAME)) [[unlikely]]
		return ca::failure{ca::errc::no_space};

	const bool waits = !this->_reserve_output(bound + ca::min(RESERVE, _limits.output_buffer - bound));
	if (waits) {
		s->_head = static_cast<char*>(_memory._allocate(_memory._context, bound));
		if (s->_head == nullptr) [[unlikely]]
			return ca::failure{ca::errc::out_of_memory};
		s->_head_room = bound;
	}
	ca::byte* const start = waits ? reinterpret_cast<ca::byte*>(s->_head) : _output + _output_end;
	hpack_writer writer{start + ca::http::impl::H2_HEADER};
	writer.put_status(status);
	for (const ca::http::field& f : fields)
		writer.put_field(f.name(), f.value());
	if (!dated)
		writer.put_field("date", date);
	if (length.has_value() && !bodyless) {
		char digits[DECIMAL_DIGITS];
		ca::usz first = DECIMAL_DIGITS;
		ca::u64 value = *length;
		do {
			digits[--first] = static_cast<char>('0' + value % 10U);
			value /= 10U;
		} while (value != 0U);
		writer.put_field("content-length", ca::sv::str{digits + first, DECIMAL_DIGITS - first});
	}

	const ca::usz size = static_cast<ca::usz>(writer._at - start);
	   s->_begun = true;
	   s->_sized = length.has_value() || bodyless;
	    s->_left = length.value_or(0U);
	   s->_muted = bodyless || s->_request._method == "HEAD";
	s->_end_sent = s->_muted || (length.has_value() && *length == 0U);
	put_header(start, h2_frame::headers, s->_end_sent ? END_HEADERS | END_STREAM : END_HEADERS, s->_id, size - ca::http::impl::H2_HEADER);
	if (waits)
		s->_head_size = size;
	else
		_output_end += size;
	return ca::result<void>{};
}

[[nodiscard]] auto ca::http::impl::h2_core::send(const ca::u64 id, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	ca::http::impl::h2_stream* const s = this->_live(id);
	if (s == nullptr) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	if (!s->_begun || s->_finishing || (s->_sized && !s->_muted && bytes.size() > s->_left)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	if (s->_muted)
		return bytes.size();

	ca::usz taken = 0U;
	while (taken != bytes.size()) {
		const ca::usz count = ca::min(ca::min(bytes.size() - taken, this->sendable(id)), ca::http::impl::H2_MAX_FRAME);
		if (count == 0U)
			break;
		s->_left -= s->_sized ? count : 0U;
		s->_end_sent = s->_sized && s->_left == 0U;
		this->_put_frame(h2_frame::data, s->_end_sent ? END_STREAM : ca::byte{0U}, s->_id, count);
		ca::copy_bytes(_output + _output_end, bytes.data() + taken, count);
		_output_end += count;
		 s->_window -= static_cast<ca::i64>(count);
		    _window -= static_cast<ca::i64>(count);
		      taken += count;
	}
	return taken;
}

[[nodiscard]] auto ca::http::impl::h2_core::finish(const ca::u64 id) noexcept -> ca::result<void> {

	ca::http::impl::h2_stream* const s = this->_live(id);
	if (s == nullptr) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	if (!s->_begun || s->_finishing || (s->_sized && !s->_muted && s->_left != 0U)) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	s->_finishing = true;
	this->_try_finish(*s);
	return ca::result<void>{};
}

[[nodiscard]] auto ca::http::impl::h2_core::respond(const ca::u64 id, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::span<const ca::byte> body, const ca::sv::str date) noexcept -> ca::result<void> {

	const ca::http::impl::h2_stream* const s = this->_live(id);
	if (s == nullptr) [[unlikely]]
		return ca::failure{ca::errc::not_connected};
	const bool sends = !body.empty() && status != 304U && s->_request._method != "HEAD";
	const ca::usz frames = body.size() / ca::http::impl::H2_MAX_FRAME + 1U;
	const ca::usz needed = head_bound(fields, date) + body.size() + frames * ca::http::impl::H2_HEADER + CLOSING + RESERVE;
	if (sends && !s->_begun && (this->_free_output() < needed || ca::min(s->_window, _window) < static_cast<ca::i64>(body.size())))
		return ca::failure{ca::errc::no_space};
	const auto begun = this->begin(id, status, fields, ca::optional<ca::u64>{body.size()}, date);
	if (!begun) [[unlikely]]
		return begun.propagate();
	const auto taken = this->send(id, body);
	if (!taken) [[unlikely]]
		return taken.propagate();
	return this->finish(id);
}
