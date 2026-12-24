#ifndef ca_collections_http_impl_h1_core_hpp
#define ca_collections_http_impl_h1_core_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/engine_limits.hpp"
#include "5-collections/http/event.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/request.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- H1 CORE ------------------------------------------------------------

	/* @DOC What an h1_core waits for: nothing (between requests), the rest of a head, of a body, or
	   the response. */
	enum class h1_wait : ca::u8 {
		request,
		head,
		body,
		response,
	};


	/* @DOC The server side of an HTTP/1 connection over memory the caller lends, without I/O, clock
	   or allocation: ca::http::h1_engine without its block. Bytes go into input_window() and
	   received(), requests come out of next_event(), and what the response calls write comes out of
	   output(). One exchange at a time; the next request is parsed once the response is finished and
	   the body read, and never while more than half the output waits to be sent.

	   The input buffer holds, in order, the head of the current request, which stays in place while
	   its exchange lasts, then the body bytes not consumed yet. Framing is strict where two readers
	   of the same bytes could disagree (RFC 9112 11.2): a line ends with CR LF, a field appears on
	   one line, Content-Length appears once, in digits, and never with Transfer-Encoding. */
	class h1_core final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::http::impl::h1_core;

			enum class body_state : ca::u8 {
				fixed,
				chunk_size_first,
				chunk_size,
				chunk_extension,
				chunk_size_lf,
				chunk_data,
				chunk_data_cr,
				chunk_data_lf,
				trailer_first,
				trailer_line,
				trailer_lf,
				last_lf,
				done,
			};

			enum class body_step : ca::u8 {
				bytes,
				more,
				done,
				failed,
			};

			enum class response_state : ca::u8 {
				waiting,
				fixed,
				chunked,
				until_close,
				done,
			};


			// -- private constants ------------------------------------------

			static constexpr ca::usz FINAL_CHUNK = 5U;
			static constexpr ca::usz CHUNK_FRAME = 12U;
			static constexpr ca::u64 DRAIN_LIMIT = 65536U;


			// -- private members --------------------------------------------

			char* _input;
			char* _output;
			ca::http::field* _fields;
			ca::usz _input_size;
			ca::usz _output_size;
			ca::usz _max_fields;
			ca::usz _max_head;
			ca::u64 _max_body;

			ca::usz _at;
			ca::usz _end;
			ca::usz _pinned;
			ca::usz _scanned;
			ca::usz _line;
			ca::usz _unconsumed;

			ca::usz _output_at;
			ca::usz _output_end;

			ca::u64 _stream;
			ca::u64 _body_left;
			ca::u64 _body_total;
			ca::u64 _drained;
			ca::usz _framing;
			ca::u64 _response_left;
			ca::u32 _refusal;

			ca::http::request _request;
			body_state _body;
			response_state _response;
			bool _exchange;
			bool _end_reported;
			bool _blank_skipped;
			bool _expects_continue;
			bool _body_abandoned;
			bool _muted;
			bool _last;
			bool _ended;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Over nothing: assign a usable one before any call. */
			h1_core(void) noexcept
			: self{nullptr, nullptr, nullptr, ca::http::engine_limits{}} {
			}

			/* @DOC Over max_head + input_buffer bytes at input, output_buffer at output and max_fields
			   fields, as limits says. */
			h1_core(char* const input, char* const output, ca::http::field* const fields, const ca::http::engine_limits& limits) noexcept
			: _input{input}, _output{output}, _fields{fields}, _input_size{limits.max_head + limits.input_buffer}, _output_size{limits.output_buffer}, _max_fields{limits.max_fields}, _max_head{limits.max_head}, _max_body{limits.max_body}, _at{0U}, _end{0U}, _pinned{0U}, _scanned{0U}, _line{0U}, _unconsumed{0U}, _output_at{0U}, _output_end{0U}, _stream{0U}, _body_left{0U}, _body_total{0U}, _drained{0U}, _framing{0U}, _response_left{0U}, _refusal{0U}, _request{}, _body{body_state::done}, _response{response_state::waiting}, _exchange{false}, _end_reported{false}, _blank_skipped{false}, _expects_continue{false}, _body_abandoned{false}, _muted{false}, _last{false}, _ended{false} {
			}


			// -- accessors --------------------------------------------------

			/* @DOC What it waits for. */
			[[nodiscard]] auto waits_for(void) const noexcept -> ca::http::impl::h1_wait;

			/* @DOC The head of the current request. */
			[[nodiscard]] constexpr auto request(void) const noexcept -> const ca::http::request& {
				return _request;
			}

			/* @DOC The current exchange, or the last one: 1, 2, ... */
			[[nodiscard]] constexpr auto stream(void) const noexcept -> ca::u64 {
				return _stream;
			}

			/* @DOC What was received and not read yet. */
			[[nodiscard]] constexpr auto unread(void) const noexcept -> ca::span<const char> {
				return ca::span<const char>{_input + _at, _end - _at};
			}

			/* @DOC Whether it has room for more input, and a use for it. */
			[[nodiscard]] auto wants_input(void) const noexcept -> bool;

			/* @DOC Whether the peer ended its side. */
			[[nodiscard]] constexpr auto input_ended(void) const noexcept -> bool {
				return _ended;
			}

			/* @DOC Whether the connection is over: no exchange, none to come, nothing to send. */
			[[nodiscard]] constexpr auto is_finished(void) const noexcept -> bool {
				return _last && !_exchange && _output_at == _output_end;
			}

			/* @DOC Whether stream's response has begun; false for an exchange that ended. */
			[[nodiscard]] constexpr auto response_begun(const ca::u64 stream) const noexcept -> bool {
				return _exchange && stream == _stream && _response != response_state::waiting;
			}

			/* @DOC Whether the current exchange's response is finished. */
			[[nodiscard]] constexpr auto response_done(void) const noexcept -> bool {
				return _exchange && _response == response_state::done;
			}

			/* @DOC Response bytes waiting to be sent; sent() takes them off. */
			[[nodiscard]] constexpr auto output(void) const noexcept -> ca::span<const char> {
				return ca::span<const char>{_output + _output_at, _output_end - _output_at};
			}

			/* @DOC How many bytes send() would take now for the current response. */
			[[nodiscard]] auto sendable(void) const noexcept -> ca::usz;


			// -- input ------------------------------------------------------

			/* @DOC Room for bytes from the peer, empty when wants_input() is false. Moves what is
			   buffered when that makes room; ends the views of consumed body bytes. */
			[[nodiscard]] auto input_window(void) noexcept -> ca::span<char>;

			/* @DOC count bytes were put at the start of input_window(). */
			constexpr auto received(const ca::usz count) noexcept -> void {
				_end += count;
			}

			/* @DOC The peer will send no more. */
			constexpr auto receive_end(void) noexcept -> void {
				_ended = true;
			}

			/* @DOC The next event the input holds; nothing when it needs more input, or the response.
			   A failure is a request it refuses, status_of saying how: the exchange, if any, is over,
			   the refusal is in output() unless a response had begun, and the connection closes after
			   it. */
			[[nodiscard]] auto next_event(void) noexcept -> ca::result<ca::optional<ca::http::event>>;

			/* @DOC The caller is done with count more of the body bytes received. */
			[[nodiscard]] auto consume(ca::u64 stream, ca::usz count) noexcept -> ca::result<void>;


			// -- output -----------------------------------------------------

			/* @DOC Writes a response head; date fills the date field when fields has none and date is
			   not empty. */
			[[nodiscard]] auto begin(ca::u64 stream, ca::u32 status, ca::borrowed_slice<const ca::http::field> fields, ca::optional<ca::u64> length, ca::sv::str date) noexcept -> ca::result<void>;

			/* @DOC Takes as much of bytes as there is room for. */
			[[nodiscard]] auto send(ca::u64 stream, ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz>;

			/* @DOC Ends the response. */
			[[nodiscard]] auto finish(ca::u64 stream) noexcept -> ca::result<void>;

			/* @DOC begin, send and finish of a body that fits whole, or errc::no_space, nothing
			   written. */
			[[nodiscard]] auto respond(ca::u64 stream, ca::u32 status, ca::borrowed_slice<const ca::http::field> fields, ca::span<const ca::byte> body, ca::sv::str date) noexcept -> ca::result<void>;

			/* @DOC The first count bytes of output() are sent. */
			auto sent(ca::usz count) noexcept -> void;

			/* @DOC No request after the current one: the connection ends with its response. */
			constexpr auto close_after(void) noexcept -> void {
				_last = true;
			}

			/* @DOC Answers status for the caller's own reasons (a timeout), as a request next_event
			   refuses. */
			auto refuse(ca::u32 status) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			auto _shift_input(ca::usz from, ca::usz to) noexcept -> void;

			[[nodiscard]] auto _next_request(void) noexcept -> ca::result<ca::optional<ca::http::event>>;

			[[nodiscard]] auto _parse_head(ca::usz head_end) noexcept -> ca::u32;

			[[nodiscard]] auto _parse_request_line(ca::sv::str line) noexcept -> ca::u32;

			[[nodiscard]] auto _parse_target(ca::sv::str target) noexcept -> ca::u32;

			[[nodiscard]] auto _next_body(ca::span<const ca::byte>& bytes) noexcept -> body_step;

			[[nodiscard]] auto _frame(char c) noexcept -> ca::u32;

			auto _end_exchange(void) noexcept -> void;

			[[nodiscard]] auto _reserve_output(ca::usz count) noexcept -> bool;

			auto _append(ca::sv::str text) noexcept -> void;

			[[nodiscard]] auto _free_output(void) const noexcept -> ca::usz {
				return _output_size - (_output_end - _output_at);
			}

	}; // class h1_core

} // namespace ca::http::impl

#endif // ca_collections_http_impl_h1_core_hpp
