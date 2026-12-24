/* @DOC The client side of an HTTP/1.1 connection without I/O: requests in, bytes out, bytes in,
   events out.

   Performance:
   - Layout: one block from A holds everything the connection buffers (engine_limits: about 52 KiB
     by default), allocated by make and never grown; nothing else is allocated, whatever the peer
     sends. The engine itself is under 400 bytes.
   - A response is read as h1_engine reads a request, by the same code: its head scanned once and
     parsed in one pass, every view into the input buffer, body bytes handed out where they were
     received.
   - Request bytes are copied once, into the output buffer. */
#ifndef ca_collections_http_h1_client_engine_hpp
#define ca_collections_http_h1_client_engine_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/numeric/min.hpp"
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
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/h1_client_core.hpp"
#include "5-collections/http/impl/h1_memory.hpp"
#include "5-collections/http/response_event.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- H1 CLIENT ENGINE -----------------------------------------------

		/* @DOC Speaks HTTP/1.1 for a client over any transport, a test's strings included. Write a
		   request with begin, send and finish, write out output(), telling it with sent, give it what
		   the peer sends (receive, or input_window and received to read in place), and take its events
		   until there is none. Once the end event came, is_ready() says whether the connection takes
		   another request.

		   One exchange at a time, named by its stream: a call for one that ended fails with
		   errc::not_connected. Framing (Host, Content-Length, chunks, responses without a body,
		   informational responses) is the engine's: a request that names such a field fails with
		   errc::invalid_argument, as does one whose fields hold a line break.

		   Moving the engine ends the views it gave. */
		template <ca::is_allocator A = ca::heap>
		class h1_client_engine final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::h1_client_engine<A>;


			public:

				// -- public types -------------------------------------------

				using allocator_type = A;

				/* @DOC The same engine over allocator B. */
				template <ca::is_allocator B>
				using rebind = ca::http::h1_client_engine<B>;


			private:

				// -- private constants --------------------------------------

				static constexpr ca::http::engine_limits DEFAULTS{};


				// -- private members ----------------------------------------

				ca::http::impl::h1_client_core _core;
				ca::allocation                 _block;
				[[no_unique_address]] A        _allocator;


				// -- private lifecycle --------------------------------------

				h1_client_engine(const A& allocator, const ca::allocation block, const ca::http::engine_limits& limits) noexcept
				: _core{ca::http::impl::h1_client_core_over(block.data(), limits)}, _block{block}, _allocator{allocator} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				h1_client_engine(const self&) = delete;

				/* @DOC Takes other's connection; other is left over nothing. */
				h1_client_engine(self&& other) noexcept
				: _core{other._core}, _block{other._block}, _allocator{other._allocator} {

					 other._core = ca::http::impl::h1_client_core{};
					other._block = ca::allocation{nullptr, 0U};
				}

				/* @DOC An engine for one new connection, its memory from allocator. The limits are those
				   of responses. errc::invalid_argument for limits too small to work with, as
				   h1_engine::make_in. */
				[[nodiscard]] static auto make_in(const A& allocator, const ca::http::engine_limits& limits = self::DEFAULTS) noexcept -> ca::result<self> {

					if (!ca::http::impl::are_usable(limits)) [[unlikely]]
						return ca::failure{ca::errc::invalid_argument};
					const auto block = allocator.allocate(ca::http::impl::h1_memory(limits), alignof(ca::http::field));
					if (!block) [[unlikely]]
						return block.propagate();
					return self{allocator, *block, limits};
				}

				/* @DOC make_in over A{}. */
				[[nodiscard]] static auto make(const ca::http::engine_limits& limits = self::DEFAULTS) noexcept -> ca::result<self> requires ca::is_stateless_allocator<A> {
					return self::make_in(A{}, limits);
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				auto operator=(self&&) -> self& = delete;


				// -- accessors ----------------------------------------------

				/* @DOC Whether a request may begin. */
				[[nodiscard]] auto is_ready(void) const noexcept -> bool {
					return _core.is_ready();
				}

				/* @DOC Whether the connection is over: close it. */
				[[nodiscard]] auto is_finished(void) const noexcept -> bool {
					return _core.is_finished();
				}

				/* @DOC Whether more input is of use now, and has room. */
				[[nodiscard]] auto wants_input(void) const noexcept -> bool {
					return _core.wants_input();
				}

				/* @DOC The bytes to send to the peer. */
				[[nodiscard]] auto output(void) const noexcept -> ca::span<const char> {
					return _core.output();
				}


				// -- output -------------------------------------------------

				/* @DOC Writes the head of a request whose body is length bytes, 0 for none, or of unknown
				   length, and returns the exchange it opens. target is the path and the query
				   ("/a?b=c", or "*" for OPTIONS), percent-encoded already; authority the host the
				   request is for, with its port when it is not 80. errc::busy during an exchange,
				   errc::not_connected once the connection is over, errc::no_space when the head does not
				   fit the output buffer. CONNECT is errc::invalid_argument. */
				[[nodiscard]] auto begin(const ca::sv::str method, const ca::sv::str target, const ca::sv::str authority, const ca::borrowed_slice<const ca::http::field> fields, const ca::optional<ca::u64> length = ca::nullopt) noexcept -> ca::result<ca::u64> {
					return _core.begin(method, target, authority, fields, length);
				}

				/* @DOC Takes bytes of the body, up to the room there is; returns how many. */
				[[nodiscard]] auto send(const ca::u64 stream, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {
					return _core.send(stream, bytes);
				}

				/* @DOC Ends the request, also one without a body. errc::invalid_argument when fewer bytes
				   than announced were sent. */
				[[nodiscard]] auto finish(const ca::u64 stream) noexcept -> ca::result<void> {
					return _core.finish(stream);
				}

				/* @DOC The first count bytes of output() went to the peer. */
				auto sent(const ca::usz count) noexcept -> void {
					_core.sent(count);
				}


				// -- input --------------------------------------------------

				/* @DOC Copies as much of bytes as there is room for; returns how many. Less than all means
				   events are to be taken, or body bytes consumed, first. */
				[[nodiscard]] auto receive(const ca::span<const ca::byte> bytes) noexcept -> ca::usz {

					const ca::span<char> window = _core.input_window();
					const ca::usz count = ca::min(window.size(), bytes.size());
					ca::copy_bytes(window.data(), bytes.data(), count);
					_core.received(count);
					return count;
				}

				/* @DOC Room to read into, empty when wants_input() is false. */
				[[nodiscard]] auto input_window(void) noexcept -> ca::span<char> {
					return _core.input_window();
				}

				/* @DOC count bytes were put at the start of input_window(). */
				auto received(const ca::usz count) noexcept -> void {
					_core.received(count);
				}

				/* @DOC The peer closed the connection, which is how the body of some responses ends. */
				auto receive_end(void) noexcept -> void {
					_core.receive_end();
				}

				/* @DOC What happened next, or nothing: more input is needed, or body bytes are to be
				   consumed. The response may come before the request is finished; a connection it ends
				   on then takes no other. A failure ends the connection: errc::protocol_error for a
				   response that breaks the protocol, errc::no_space for one over a limit,
				   errc::connection_reset for one that stops before its end. */
				[[nodiscard]] auto next_event(void) noexcept -> ca::result<ca::optional<ca::http::response_event>> {
					return _core.next_event();
				}

				/* @DOC Gives back count bytes of body events: only then does their room take more, so a
				   caller that stops consuming stops the peer. */
				[[nodiscard]] auto consume(const ca::u64 stream, const ca::usz count) noexcept -> ca::result<void> {
					return _core.consume(stream, count);
				}


				// -- cleanup ------------------------------------------------

				/* @DOC Gives the memory back; the engine is over nothing after. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					if (_block.data() != nullptr)
						_allocator.deallocate(_block, alignof(ca::http::field));
					_block = ca::allocation{nullptr, 0U};
					 _core = ca::http::impl::h1_client_core{};
					return ca::result<void>{};
				}

		}; // class h1_client_engine

	} // namespace http

} // namespace ca

#endif // ca_collections_http_h1_client_engine_hpp
