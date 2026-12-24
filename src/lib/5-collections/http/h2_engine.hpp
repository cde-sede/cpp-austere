/* @DOC The server side of an HTTP/1.0 and 1.1 connection without I/O: bytes in, events out,
   responses in, bytes out.

   Performance:
   - Layout: one block from A holds everything the connection buffers (engine_limits: about 52 KiB
     by default), allocated by make and never grown; nothing else is allocated, whatever the peer
     sends. The engine itself is under 400 bytes.
   - A head is scanned for its end once, resuming where the last bytes stopped, then parsed in one
     pass: names lowercased in place through a 256-byte table, values checked 16 bytes at a time.
     Every view of the request points into the input buffer; nothing is copied.
   - Body bytes are handed out where they were received. Buffered input moves only to make room,
     and only once consumed.
   - Response bytes are copied once, into the output buffer. */
#ifndef ca_collections_http_h2_engine_hpp
#define ca_collections_http_h2_engine_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/numeric/align_up.hpp"
#include "1-primitives/numeric/min.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_stateless_allocator.hpp"
#include "5-collections/http/engine_limits.hpp"
#include "5-collections/http/event.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/h2_core.hpp"
#include "5-collections/http/impl/h1_memory.hpp"
#include "5-collections/http/impl/h2_stream.hpp"
#include "5-collections/http/impl/stream_memory.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- H2 ENGINE ------------------------------------------------------

		/* @DOC Speaks HTTP/2 for a server over any transport, as h1_engine does HTTP/1: the same calls,
		   the same events, but the events and the answers of several exchanges mix, each named by its
		   stream. Three things differ:
		   - An exchange may end alone: after a cancelled or refused event, calls for it fail with
		     errc::not_connected, and the connection goes on.
		   - The body of an exchange is held apart from the others', limits.stream_buffer bytes, so one
		     that is not consumed holds back only its own peer.
		   - send takes less than all when the peer has no room for more, however empty output() is:
		     what it sends next may open it again, so ask sendable after taking events.

		   Views of a request last until next_event is called after its exchange ended. The peer is one
		   that speaks HTTP/2 already: agreed on by TLS (ALPN "h2") or known to. */
		template <ca::is_allocator A = ca::heap>
		class h2_engine final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::h2_engine<A>;
				using core = ca::http::impl::h2_core;

				/* The core, and the allocator its streams come from, where neither moves. */
				struct state final {

						using self = ca::http::h2_engine<A>::state;

						A _allocator;
						core _core;

						state(const A& allocator, const ca::http::engine_limits& limits, void* const own, char* const shared) noexcept
						: _allocator{allocator}, _core{own, reinterpret_cast<ca::http::field*>(shared), shared + limits.max_fields * sizeof(ca::http::field), shared + limits.max_fields * sizeof(ca::http::field) + limits.max_head, limits, ca::http::impl::stream_memory{&_allocator, &ca::http::h2_engine<A>::_allocate, &ca::http::h2_engine<A>::_deallocate, 0U, alignof(ca::http::impl::h2_stream)}} {
						}

				}; // struct state


			public:

				// -- public types -------------------------------------------

				using allocator_type = A;

				/* @DOC The same engine over allocator B. */
				template <ca::is_allocator B>
				using rebind = ca::http::h2_engine<B>;


			private:

				// -- private constants --------------------------------------

				static constexpr ca::http::engine_limits DEFAULTS{};


				// -- private members ----------------------------------------

				state* _state;
				ca::usz _size;


				// -- private lifecycle --------------------------------------

				h2_engine(state* const made, const ca::usz size) noexcept
				: _state{made}, _size{size} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				h2_engine(const self&) = delete;

				/* @DOC Takes other's connection, the views it gave staying valid; other is left over nothing. */
				h2_engine(self&& other) noexcept
				: _state{ca::exchange(other._state, nullptr)}, _size{other._size} {
				}

				/* @DOC An engine for one new connection, its memory from allocator, a block now and one per
				   exchange. errc::invalid_argument for limits too small to work with, as h1_engine's,
				   or without streams. */
				[[nodiscard]] static auto make_in(const A& allocator, const ca::http::engine_limits& limits = self::DEFAULTS) noexcept -> ca::result<self> {

					if (!ca::http::impl::are_usable(limits)) [[unlikely]]
						return ca::failure{ca::errc::invalid_argument};
					ca::usz own = sizeof(state) + limits.max_fields * sizeof(ca::http::field) + limits.max_head + limits.output_buffer;
					(void)ca::align_up(own, alignof(state));
					const ca::usz size = own + core::own_memory(limits);
					const auto block = allocator.allocate(size, alignof(state));
					if (!block) [[unlikely]]
						return block.propagate();
					char* const memory = static_cast<char*>(block->data());
					state* const made = static_cast<state*>(block->data());
					ca::construct_at(made, allocator, limits, memory + own, memory + sizeof(state));
					return self{made, size};
				}

				/* @DOC make_in over A{}. */
				[[nodiscard]] static auto make(const ca::http::engine_limits& limits = self::DEFAULTS) noexcept -> ca::result<self> requires ca::is_stateless_allocator<A> {
					return self::make_in(A{}, limits);
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				auto operator=(self&&) -> self& = delete;


				// -- accessors ----------------------------------------------

				/* @DOC Whether more input is of use now, and has room. */
				[[nodiscard]] auto wants_input(void) const noexcept -> bool {
					return _state->_core.wants_input();
				}

				/* @DOC Whether the connection is over: close it. */
				[[nodiscard]] auto is_finished(void) const noexcept -> bool {
					return _state->_core.is_finished();
				}

				/* @DOC How much send would take now for stream. */
				[[nodiscard]] auto sendable(const ca::u64 stream) const noexcept -> ca::usz {
					return _state->_core.sendable(stream);
				}

				/* @DOC The bytes to send to the peer. */
				[[nodiscard]] auto output(void) const noexcept -> ca::span<const char> {
					return _state->_core.output();
				}


				// -- input --------------------------------------------------

				/* @DOC Copies as much of bytes as there is room for; returns how many. Less than all means
				   events are to be taken, or body bytes consumed, first; what comes after the last
				   request of a connection is never taken. */
				[[nodiscard]] auto receive(const ca::span<const ca::byte> bytes) noexcept -> ca::usz {

					const ca::span<char> window = _state->_core.input_window();
					const ca::usz count = ca::min(window.size(), bytes.size());
					ca::copy_bytes(window.data(), bytes.data(), count);
					_state->_core.received(count);
					return count;
				}

				/* @DOC Room to read into, empty when wants_input() is false. */
				[[nodiscard]] auto input_window(void) noexcept -> ca::span<char> {
					return _state->_core.input_window();
				}

				/* @DOC count bytes were put at the start of input_window(). */
				auto received(const ca::usz count) noexcept -> void {
					_state->_core.received(count);
				}

				/* @DOC The peer ended its side of the connection. Requests received whole are still
				   answered. */
				auto receive_end(void) noexcept -> void {
					_state->_core.receive_end();
				}

				/* @DOC What happened next, or nothing: more input, or a response, is needed. A failure is
				   a request that cannot be accepted (ca::http::status_of names the status); the answer to
				   it is already in output(), and the connection ends after it. */
				[[nodiscard]] auto next_event(void) noexcept -> ca::result<ca::optional<ca::http::event>> {

					_state->_core.release_finished();
					auto made = _state->_core.next_event();
					if (!made)
						_state->_core.release_all();
					return made;
				}

				/* @DOC Gives back count bytes of body events: only then does their room take more, so a
				   caller that stops consuming stops the peer. */
				[[nodiscard]] auto consume(const ca::u64 stream, const ca::usz count) noexcept -> ca::result<void> {
					return _state->_core.consume(stream, count);
				}


				// -- output -------------------------------------------------

				/* @DOC Writes a whole response. errc::no_space, nothing written, when it does not fit the
				   output buffer: begin, send and finish it instead. */
				[[nodiscard]] auto respond(const ca::u64 stream, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::sv::str body) noexcept -> ca::result<void> {
					return _state->_core.respond(stream, status, fields, body, ca::sv::str{});
				}

				/* @DOC Writes the head of a response whose body is length bytes, or of unknown length. */
				[[nodiscard]] auto begin(const ca::u64 stream, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::optional<ca::u64> length = ca::nullopt) noexcept -> ca::result<void> {
					return _state->_core.begin(stream, status, fields, length, ca::sv::str{});
				}

				/* @DOC Takes bytes of the body, up to the room there is; returns how many. */
				[[nodiscard]] auto send(const ca::u64 stream, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {
					return _state->_core.send(stream, bytes);
				}

				/* @DOC Ends the body. errc::invalid_argument when fewer bytes than announced were sent. */
				[[nodiscard]] auto finish(const ca::u64 stream) noexcept -> ca::result<void> {
					return _state->_core.finish(stream);
				}

				/* @DOC The first count bytes of output() went to the peer. */
				auto sent(const ca::usz count) noexcept -> void {
					_state->_core.sent(count);
				}

				/* @DOC Gives an exchange up, the others going on; false when the output is too full to tell the
				   peer yet. */
				[[nodiscard]] auto reset(const ca::u64 stream) noexcept -> bool {
					return _state->_core.reset(stream);
				}

				/* @DOC Takes no exchange after those open, and ends the connection with the last. */
				auto close_after(void) noexcept -> void {

					_state->_core.release_finished();
					_state->_core.close_after();
				}


				// -- cleanup ------------------------------------------------

				/* @DOC Ends every exchange and gives the memory back; the engine is over nothing after. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					if (_state == nullptr)
						return ca::result<void>{};
					state* const held = ca::exchange(_state, nullptr);
					const A allocator = held->_allocator;
					held->_core.release_all();
					ca::destroy_at(held);
					allocator.deallocate(ca::allocation{held, _size}, alignof(state));
					return ca::result<void>{};
				}


			private:

				// -- private methods ----------------------------------------

				[[nodiscard]] static auto _allocate(void* const allocator, const ca::usz size) noexcept -> void* {

					const auto block = static_cast<const A*>(allocator)->allocate(size, alignof(ca::http::impl::h2_stream));
					return block ? block->data() : nullptr;
				}

				static auto _deallocate(void* const allocator, void* const block, const ca::usz size) noexcept -> void {
					static_cast<const A*>(allocator)->deallocate(ca::allocation{block, size}, alignof(ca::http::impl::h2_stream));
				}

		}; // class h2_engine

	} // namespace http

} // namespace ca

#endif // ca_collections_http_h2_engine_hpp
