#ifndef ca_collections_http_impl_h1_client_core_hpp
#define ca_collections_http_impl_h1_client_core_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/engine_limits.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/body_reader.hpp"
#include "5-collections/http/impl/head_scanner.hpp"
#include "5-collections/http/response.hpp"
#include "5-collections/http/response_event.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- H1 CLIENT CORE -----------------------------------------------------

	/* @DOC The client side of an HTTP/1 connection over memory the caller lends, without I/O, clock
	   or allocation: ca::http::h1_client_engine without its block. One exchange at a time, never
	   pipelined: a request is written with begin, send and finish, its response comes out of
	   next_event(), and the next request may begin once the end was reported.

	   The input buffer holds, in order, the head of the response, which stays in place while its
	   exchange lasts, then the body bytes not consumed yet. Framing is as strict as h1_core's. The
	   request stays in the output buffer, sent or not, as long as nothing needs its room: a request
	   lost with a connection the peer had already given up is sent again from there (replay). */
	class h1_client_core final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::http::impl::h1_client_core;

			enum class request_state : ca::u8 {
				fixed,
				chunked,
				done,
			};


			// -- private constants ------------------------------------------

			static constexpr ca::u32 MAX_INTERIMS = 32U;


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
			ca::usz _unconsumed;

			ca::usz _output_at;
			ca::usz _output_end;

			ca::u64 _stream;
			ca::u64 _request_left;
			ca::u32 _interims;

			ca::http::response _response;
			ca::http::impl::head_scanner _scanner;
			ca::http::impl::body_reader _body;
			request_state _request;
			bool _exchange;
			bool _head_read;
			bool _is_head;
			bool _idempotent;
			bool _moved;
			bool _dropping;
			bool _heard;
			bool _last;
			bool _ended;
			bool _cut;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Over nothing: assign a usable one before any call. */
			h1_client_core(void) noexcept
			: self{nullptr, nullptr, nullptr, ca::http::engine_limits{}} {
			}

			/* @DOC Over max_head + input_buffer bytes at input, output_buffer at output and max_fields
			   fields, as limits says. */
			h1_client_core(char* const input, char* const output, ca::http::field* const fields, const ca::http::engine_limits& limits) noexcept
			: _input{input}, _output{output}, _fields{fields}, _input_size{limits.max_head + limits.input_buffer}, _output_size{limits.output_buffer}, _max_fields{limits.max_fields}, _max_head{limits.max_head}, _max_body{limits.max_body}, _at{0U}, _end{0U}, _pinned{0U}, _unconsumed{0U}, _output_at{0U}, _output_end{0U}, _stream{0U}, _request_left{0U}, _interims{0U}, _response{}, _scanner{0U, 0U}, _body{limits.max_body, limits.max_head}, _request{request_state::done}, _exchange{false}, _head_read{false}, _is_head{false}, _idempotent{false}, _moved{false}, _dropping{false}, _heard{false}, _last{false}, _ended{false}, _cut{false} {
			}


			// -- accessors --------------------------------------------------

			/* @DOC The head of the current response, or of the last one until the next request. */
			[[nodiscard]] constexpr auto response(void) const noexcept -> const ca::http::response& {
				return _response;
			}

			/* @DOC The current exchange, or the last one: 1, 2, ... */
			[[nodiscard]] constexpr auto stream(void) const noexcept -> ca::u64 {
				return _stream;
			}

			/* @DOC Whether a request may begin: no exchange, and the connection goes on. */
			[[nodiscard]] constexpr auto is_ready(void) const noexcept -> bool {
				return !_exchange && !_last && !_ended;
			}

			/* @DOC Whether the connection is of no more use: no exchange, and none may begin. */
			[[nodiscard]] constexpr auto is_finished(void) const noexcept -> bool {
				return !_exchange && (_last || _ended);
			}

			/* @DOC Whether the response's head was read. */
			[[nodiscard]] constexpr auto has_response(void) const noexcept -> bool {
				return _exchange && _head_read;
			}

			/* @DOC Whether the current request was written whole; not whether it was sent. */
			[[nodiscard]] constexpr auto request_done(void) const noexcept -> bool {
				return _request == request_state::done;
			}

			[[nodiscard]] constexpr auto input_ended(void) const noexcept -> bool {
				return _ended;
			}

			/* @DOC Whether it has room for more input, and a use for it. Between exchanges it has: any
			   byte then, or the end of the connection, is one to give up. */
			[[nodiscard]] auto wants_input(void) const noexcept -> bool;

			/* @DOC Request bytes waiting to be sent; sent() takes them off. */
			[[nodiscard]] constexpr auto output(void) const noexcept -> ca::span<const char> {
				return ca::span<const char>{_output + _output_at, _output_end - _output_at};
			}

			/* @DOC How many bytes send() would take now for the current request. */
			[[nodiscard]] auto sendable(void) const noexcept -> ca::usz;

			/* @DOC Whether the current request can be sent again over a new connection: nothing came
			   back, all that was written is still held, and the peer did not get any of it or its
			   method is one that may be repeated (RFC 9110 9.2.2). */
			[[nodiscard]] constexpr auto can_replay(void) const noexcept -> bool {
				return _exchange && !_heard && !_moved && (_idempotent || _output_at == 0U);
			}


			// -- input ------------------------------------------------------

			/* @DOC Room for bytes from the peer, empty when wants_input() is false. Moves what is
			   buffered when that makes room; ends the views of consumed body bytes, and between two
			   exchanges those of the last response: whatever comes then ends the connection. */
			[[nodiscard]] auto input_window(void) noexcept -> ca::span<char>;

			/* @DOC count bytes were put at the start of input_window(). */
			auto received(ca::usz count) noexcept -> void;

			/* @DOC The peer will send no more. */
			constexpr auto receive_end(void) noexcept -> void {
				_ended = true;
			}

			/* @DOC The connection ended, and not by the peer's word: a body that lasts until the end
			   is not whole then, but errc::connection_reset. */
			constexpr auto receive_cut(void) noexcept -> void {

				_ended = true;
				  _cut = true;
			}

			/* @DOC The next event the input holds; nothing when it needs more input, or body bytes to be
			   consumed. A failure ends the exchange and the connection: errc::protocol_error for a
			   response that breaks the protocol, errc::no_space for one over a limit,
			   errc::connection_reset for one the peer left before its end. */
			[[nodiscard]] auto next_event(void) noexcept -> ca::result<ca::optional<ca::http::response_event>>;

			/* @DOC The caller is done with count more of the body bytes received. */
			[[nodiscard]] auto consume(ca::u64 stream, ca::usz count) noexcept -> ca::result<void>;


			// -- output -----------------------------------------------------

			/* @DOC Writes a request head and returns the exchange it opens; see h1_client_engine. */
			[[nodiscard]] auto begin(ca::sv::str method, ca::sv::str target, ca::sv::str authority, ca::borrowed_slice<const ca::http::field> fields, ca::optional<ca::u64> length) noexcept -> ca::result<ca::u64>;

			/* @DOC Takes as much of bytes as there is room for. */
			[[nodiscard]] auto send(ca::u64 stream, ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz>;

			/* @DOC Ends the request. */
			[[nodiscard]] auto finish(ca::u64 stream) noexcept -> ca::result<void>;

			/* @DOC The first count bytes of output() are sent. */
			constexpr auto sent(const ca::usz count) noexcept -> void {
				_output_at += count;
			}

			/* @DOC The peer takes no more: what was not sent is dropped, as is what the caller still
			   writes, and the connection ends with the response, which may still come. */
			auto stop_sending(void) noexcept -> void;

			/* @DOC The connection is another one, new: the request goes out again from its start. Only when
			   can_replay(). */
			auto replay(void) noexcept -> void;

			/* @DOC Gives the exchange up, and the connection with it. */
			auto abandon(void) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			auto _shift_input(ca::usz from, ca::usz to) noexcept -> void;

			[[nodiscard]] auto _fail(ca::error why) noexcept -> ca::failure<ca::error>;

			[[nodiscard]] auto _read_head(void) noexcept -> ca::result<bool>;

			[[nodiscard]] auto _parse_head(ca::usz head_end) noexcept -> ca::result<void>;

			[[nodiscard]] auto _parse_status_line(ca::sv::str line) noexcept -> bool;

			auto _end_exchange(void) noexcept -> void;

			auto _reserve_output(ca::usz count) noexcept -> void;

			[[nodiscard]] auto _free_output(void) const noexcept -> ca::usz {
				return _output_size - (_output_end - _output_at);
			}

	}; // class h1_client_core

} // namespace ca::http::impl

#endif // ca_collections_http_impl_h1_client_core_hpp
