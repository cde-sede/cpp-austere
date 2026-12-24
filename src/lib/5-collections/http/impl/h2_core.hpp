#ifndef ca_collections_http_impl_h2_core_hpp
#define ca_collections_http_impl_h2_core_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/engine_limits.hpp"
#include "5-collections/http/event.hpp"
#include "5-collections/http/event_kind.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/h1_core.hpp"
#include "5-collections/http/impl/h2_codes.hpp"
#include "5-collections/http/impl/h2_stream.hpp"
#include "5-collections/http/impl/hpack_decoder.hpp"
#include "5-collections/http/impl/stream_memory.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- H2 CORE ------------------------------------------------------------

	/* @DOC The server side of an HTTP/2 connection (RFC 9113), as h1_core is of an HTTP/1 one, but
	   with many exchanges at once, their memory taken from a stream_memory as they come. Stays where
	   it is made.

	   An exchange lasts until release(): once response_done(), or after a cancelled or refused event.
	   What the peer sends is only read while half the output is free, and the last RESERVE bytes of
	   the output are kept for answers to its control frames, so that no peer makes it hold more than
	   its buffers. Peers that open and reset streams, or chatter, without end are cut off. */
	class h2_core final {


		private:

			// -- private types ----------------------------------------------

			using  self = ca::http::impl::h2_core;
			using event = ca::optional<ca::http::event>;


			// -- private members --------------------------------------------

			ca::http::impl::stream_memory _memory;
			ca::http::engine_limits _limits;
			ca::http::impl::h2_stream** _streams;
			ca::http::field* _fields;
			char* _text;
			ca::byte* _input;
			ca::byte* _output;
			ca::usz _input_size;
			ca::usz _count;

			ca::usz _block_end;
			ca::usz _at;
			ca::usz _end;
			ca::usz _output_at;
			ca::usz _output_end;

			ca::i64 _credit;
			ca::i64 _window;
			ca::i64 _initial_window;
			ca::http::impl::h2_stream* _end_due;
			ca::http::impl::h2_stream* _continue_due;
			ca::usz _preface;
			ca::u32 _last_id;
			ca::u32 _block_id;
			ca::u32 _resets;
			ca::u32 _chatter;
			bool _block_ends;
			bool _gathering;
			bool _greeted;
			bool _last;
			bool _failed;
			bool _ended;
			bool _goaway_due;

			ca::http::impl::hpack_decoder _decoder;


		public:

			// -- public constants -------------------------------------------

			/* @DOC Output kept for control frames. */
			static constexpr ca::usz RESERVE = 128U;


			// -- public lifecycle -------------------------------------------

			/* @DOC The bytes it works in beside what the constructor's other arguments point to, aligned
			   as a pointer. */
			[[nodiscard]] static auto own_memory(const ca::http::engine_limits& limits) noexcept -> ca::usz;

			/* @DOC Over own_memory(limits) bytes at own, max_fields fields, max_head bytes at text and
			   output_buffer at output. */
			h2_core(void* own, ca::http::field* fields, char* text, char* output, const ca::http::engine_limits& limits, const ca::http::impl::stream_memory& memory) noexcept;

			h2_core(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			/* @DOC What it waits for. */
			[[nodiscard]] auto waits_for(void) const noexcept -> ca::http::impl::h1_wait;

			/* @DOC How many exchanges there are, and the index-th, in no order that lasts. */
			[[nodiscard]] auto count(void) const noexcept -> ca::usz {
				return _count;
			}

			[[nodiscard]] auto stream(const ca::usz index) const noexcept -> const ca::http::impl::h2_stream& {
				return *_streams[index];
			}

			/* @DOC The exchange id, or null. */
			[[nodiscard]] auto find(ca::u64 id) const noexcept -> ca::http::impl::h2_stream*;

			[[nodiscard]] auto wants_input(void) const noexcept -> bool;

			[[nodiscard]] auto input_ended(void) const noexcept -> bool {
				return _ended;
			}

			[[nodiscard]] auto is_finished(void) const noexcept -> bool {
				return (_last || _failed) && _count == 0U && _output_at == _output_end;
			}

			[[nodiscard]] auto response_begun(ca::u64 id) const noexcept -> bool;

			[[nodiscard]] auto response_done(ca::u64 id) const noexcept -> bool;

			/* @DOC Whether exchange id ended early. */
			[[nodiscard]] auto is_over(ca::u64 id) const noexcept -> bool;

			/* @DOC Whether the head or the end of a response waits for room in the output. */
			[[nodiscard]] auto is_waiting(ca::u64 id) const noexcept -> bool;

			/* @DOC The last exchange the peer opened. */
			[[nodiscard]] auto last_stream(void) const noexcept -> ca::u64 {
				return _last_id;
			}

			[[nodiscard]] auto output(void) const noexcept -> ca::span<const char> {
				return ca::span<const char>{reinterpret_cast<const char*>(_output) + _output_at, _output_end - _output_at};
			}

			[[nodiscard]] auto sendable(ca::u64 id) const noexcept -> ca::usz;


			// -- input ------------------------------------------------------

			[[nodiscard]] auto input_window(void) noexcept -> ca::span<char>;

			auto received(const ca::usz count) noexcept -> void {
				_end += count;
			}

			auto receive_end(void) noexcept -> void {
				_ended = true;
			}

			/* @DOC As h1_core's; a failure is the end of the connection, which output() tells the peer,
			   and of every exchange. */
			[[nodiscard]] auto next_event(void) noexcept -> ca::result<ca::optional<ca::http::event>>;

			[[nodiscard]] auto consume(ca::u64 id, ca::usz count) noexcept -> ca::result<void>;


			// -- output -----------------------------------------------------

			/* @DOC As h1_core's, but a head there is no room for now waits in memory of its own. */
			[[nodiscard]] auto begin(ca::u64 id, ca::u32 status, ca::borrowed_slice<const ca::http::field> fields, ca::optional<ca::u64> length, ca::sv::str date) noexcept -> ca::result<void>;

			[[nodiscard]] auto send(ca::u64 id, ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz>;

			[[nodiscard]] auto finish(ca::u64 id) noexcept -> ca::result<void>;

			[[nodiscard]] auto respond(ca::u64 id, ca::u32 status, ca::borrowed_slice<const ca::http::field> fields, ca::span<const ca::byte> body, ca::sv::str date) noexcept -> ca::result<void>;

			auto sent(ca::usz count) noexcept -> void;


			// -- ending -----------------------------------------------------

			/* @DOC Gives an exchange up, telling the peer; false when there is no room to tell it yet. */
			[[nodiscard]] auto reset(ca::u64 id) noexcept -> bool;

			/* @DOC Forgets an exchange, and gives its memory back. */
			auto release(ca::u64 id) noexcept -> void;

			/* @DOC release of every exchange that is over. */
			auto release_finished(void) noexcept -> void;

			/* @DOC release of every exchange. */
			auto release_all(void) noexcept -> void;

			/* @DOC No exchange after those open. */
			auto close_after(void) noexcept -> void;

			/* @DOC Gives up waiting for the peer: the requests not received whole are answered status, or
			   cut when their response had begun, and are over; the connection is too when it was waited
			   for between requests. */
			auto refuse(ca::u32 status) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			[[nodiscard]] auto _take_frame(event& made, bool& taken) noexcept -> ca::http::impl::h2_error;

			[[nodiscard]] auto _take_preface(bool& taken) noexcept -> ca::http::impl::h2_error;

			[[nodiscard]] auto _take_data(ca::u32 id, ca::byte flags, ca::span<const ca::byte> content, event& made) noexcept -> ca::http::impl::h2_error;

			[[nodiscard]] auto _take_headers(ca::u32 id, ca::byte flags, ca::span<const ca::byte> content, event& made) noexcept -> ca::http::impl::h2_error;

			[[nodiscard]] auto _gather(ca::byte flags, ca::span<const ca::byte> content, event& made) noexcept -> ca::http::impl::h2_error;

			[[nodiscard]] auto _take_block(event& made) noexcept -> ca::http::impl::h2_error;

			[[nodiscard]] auto _take_trailers(ca::http::impl::h2_stream& stream, const ca::http::impl::field_list& list, event& made) noexcept -> ca::http::impl::h2_error;

			auto _take_reset(ca::u32 id, event& made) noexcept -> void;

			[[nodiscard]] auto _take_settings(ca::byte flags, ca::span<const ca::byte> content) noexcept -> ca::http::impl::h2_error;

			[[nodiscard]] auto _take_window(ca::u32 id, ca::u32 count, event& made) noexcept -> ca::http::impl::h2_error;

			[[nodiscard]] auto _open(ca::u32 id, const ca::http::impl::field_list& list) noexcept -> ca::http::impl::h2_stream*;

			[[nodiscard]] auto _end_request(ca::http::impl::h2_stream& stream, event& made) noexcept -> bool;

			auto _break(ca::http::impl::h2_stream& stream, ca::http::impl::h2_error why, event& made) noexcept -> void;

			auto _refuse(ca::http::impl::h2_stream& stream, ca::u32 status, event& made) noexcept -> void;

			auto _grant(ca::http::impl::h2_stream& stream) noexcept -> void;

			auto _fail(ca::http::impl::h2_error why) noexcept -> void;

			[[nodiscard]] auto _live(ca::u64 id) const noexcept -> ca::http::impl::h2_stream*;

			[[nodiscard]] auto _free_output(void) const noexcept -> ca::usz {
				return _limits.output_buffer - (_output_end - _output_at);
			}

			[[nodiscard]] auto _reserve_output(ca::usz count) noexcept -> bool;

			auto _put_frame(ca::http::impl::h2_frame type, ca::byte flags, ca::u32 id, ca::usz size) noexcept -> void;

			auto _put_number(ca::u32 value, ca::usz size) noexcept -> void;

			auto _put_reset(ca::u32 id, ca::http::impl::h2_error why) noexcept -> void;

			auto _put_window(ca::u32 id, ca::u32 count) noexcept -> void;

			auto _put_status(ca::u32 id, ca::u32 status, bool ends) noexcept -> void;

			auto _put_goaway(ca::http::impl::h2_error why) noexcept -> void;

			auto _pump(void) noexcept -> void;

			auto _try_head(ca::http::impl::h2_stream& stream) noexcept -> void;

			auto _try_finish(ca::http::impl::h2_stream& stream) noexcept -> void;

	}; // class h2_core

} // namespace ca::http::impl

#endif // ca_collections_http_impl_h2_core_hpp
