#include "1-primitives/limits.hpp"
#include "1-primitives/numeric/min.hpp"
#include "5-collections/http/impl/body_reader.hpp"
#include "5-collections/http/impl/token_bytes.hpp"


namespace {

	constexpr ca::usz MAX_CHUNK_LINE = 1024U;
	constexpr ca::usz MAX_FAST_DIGITS = 15U;
	constexpr ca::u64 MAX_U64 = ca::limits<ca::u64>::max();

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

	/* The usual chunk size line, up to MAX_FAST_DIGITS digits and CR LF, all of it there: its length,
	   0 for any other, which _frame reads. */
	[[nodiscard]] constexpr auto size_line(const char* const text, const ca::usz count, ca::u64& size) noexcept -> ca::usz {

		ca::u64 value = 0U;
		ca::usz digits = 0U;
		for (; digits < count && digits < MAX_FAST_DIGITS; ++digits) {
			const ca::u32 digit = hex_value(text[digits]);
			if (digit == 16U)
				break;
			value = value << 4U | digit;
		}
		if (digits == 0U || count - digits < 2U || text[digits] != '\r' || text[digits + 1U] != '\n')
			return 0U;
		size = value;
		return digits + 2U;
	}

} // namespace


[[nodiscard]] auto ca::http::impl::body_reader::_next(const char* const input, ca::usz& at, const ca::usz end, ca::span<const ca::byte>& bytes) noexcept -> ca::http::impl::body_step {
	for (;;) {
		if (_state == state::done)
			return ca::http::impl::body_step::done;
		if (_state == state::fixed || _state == state::chunk_data) {
			if (_left == 0U) {
				_state = _state == state::fixed ? state::done : state::chunk_data_cr;
				continue;
			}
			if (at == end)
				return ca::http::impl::body_step::more;
			const ca::usz count = static_cast<ca::usz>(ca::min<ca::u64>(end - at, _left));
			bytes = ca::span<const char>{input + at, count}.bytes();
			   at += count;
			_left -= count;
			return ca::http::impl::body_step::bytes;
		}
		if (at == end)
			return ca::http::impl::body_step::more;
		if (_state == state::until_close) {
			const ca::usz count = static_cast<ca::usz>(ca::min<ca::u64>(end - at, _max_body - _total));
			if (count == 0U) {
				_refusal = 413U;
				return ca::http::impl::body_step::failed;
			}
			bytes = ca::span<const char>{input + at, count}.bytes();
			    at += count;
			_total += count;
			return ca::http::impl::body_step::bytes;
		}
		if (_state == state::chunk_data_cr && end - at >= 2U && input[at] == '\r' && input[at + 1U] == '\n') {
			at += 2U;
			_state = state::chunk_size_first;
			continue;
		}
		if (_state == state::chunk_size_first) {
			ca::u64 size = 0U;
			const ca::usz line = size_line(input + at, end - at, size);
			if (line != 0U && size != 0U && size <= _max_body - _total) {
				    at += line;
				_total += size;
				  _left = size;
				 _state = state::chunk_data;
				continue;
			}
		}
		ca::usz framed = at;
		do {
			_refusal = this->_frame(input[framed]);
			if (_refusal != 0U) {
				at = framed;
				return ca::http::impl::body_step::failed;
			}
			++framed;
		} while (framed != end && _state != state::chunk_data && _state != state::done);
		at = framed;
	}
}

/* Reads one byte of chunked framing; the status refusing it, 0 when it is right. */
[[nodiscard]] auto ca::http::impl::body_reader::_frame(const char c) noexcept -> ca::u32 {

	const bool control = (static_cast<ca::u8>(c) < 0x20U && c != '\t') || c == '\x7F';
	switch (_state) {
	case state::chunk_size_first:
		   _left = hex_value(c);
		_framing = 0U;
		  _state = state::chunk_size;
		return _left < 16U ? 0U : 400U;
	case state::chunk_size:
		if (hex_value(c) < 16U) {
			if (_left > MAX_U64 >> 4U || ++_framing > MAX_CHUNK_LINE)
				return 400U;
			_left = _left << 4U | hex_value(c);
			return 0U;
		}
		_state = c == ';' ? state::chunk_extension : state::chunk_size_lf;
		return c == ';' || c == '\r' ? 0U : 400U;
	case state::chunk_extension:
		if (c == '\r')
			_state = state::chunk_size_lf;
		else if (control || ++_framing > MAX_CHUNK_LINE)
			return 400U;
		return 0U;
	case state::chunk_size_lf:
		if (c != '\n')
			return 400U;
		if (_left > _max_body - _total)
			return 413U;
		  _total += _left;
		_framing = 0U;
		  _state = _left == 0U ? state::trailer_first : state::chunk_data;
		return 0U;
	case state::chunk_data_cr:
		_state = state::chunk_data_lf;
		return c == '\r' ? 0U : 400U;
	case state::chunk_data_lf:
		_state = state::chunk_size_first;
		return c == '\n' ? 0U : 400U;
	case state::trailer_first:
		_state = c == '\r' ? state::last_lf : state::trailer_line;
		return c == '\r' || ca::http::impl::TOKEN_BYTES[c] != '\0' ? 0U : 400U;
	case state::trailer_line:
		if (c == '\r')
			_state = state::trailer_lf;
		else if (control)
			return 400U;
		return ++_framing > _max_trailers ? 431U : 0U;
	case state::trailer_lf:
		_state = state::trailer_first;
		return c == '\n' ? 0U : 400U;
	case state::last_lf:
		_state = state::done;
		return c == '\n' ? 0U : 400U;
	case state::fixed:
	case state::until_close:
	case state::chunk_data:
	case state::done:
		break;
	}
	return 400U;
}
