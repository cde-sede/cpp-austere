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
#ifndef ca_collections_http_h1_engine_hpp
#define ca_collections_http_h1_engine_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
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
#include "5-collections/http/event.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/h1_core.hpp"
#include "5-collections/http/impl/h1_memory.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- H1 ENGINE ------------------------------------------------------

		/* @DOC Speaks HTTP/1 for a server over any transport, a test's strings included. Give it what
		   the peer sends (receive, or input_window and received to read in place), take its events
		   until there is none, answer each request with respond, or begin, send and finish, and
		   write out output(), telling it with sent. The connection is over once is_finished().

		   A request is an exchange, named by its stream: a call for one that ended fails with
		   errc::not_connected. Requests are answered in order, and the next one shows up once the
		   response to the current one is finished. Framing (Content-Length, chunks, keep-alive,
		   100-continue, bodies of HEAD) is the engine's: a response that names such a field fails with
		   errc::invalid_argument, as does one whose fields hold a line break.

		   Moving the engine ends the views it gave. */
		template <ca::is_allocator A = ca::heap>
		class h1_engine final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::h1_engine<A>;


			public:

				// -- public types -------------------------------------------

				using allocator_type = A;

				/* @DOC The same engine over allocator B. */
				template <ca::is_allocator B>
				using rebind = ca::http::h1_engine<B>;


			private:

				// -- private constants --------------------------------------

				static constexpr ca::http::engine_limits DEFAULTS{};


				// -- private members ----------------------------------------

				ca::http::impl::h1_core _core;
				ca::allocation          _block;
				[[no_unique_address]] A _allocator;


				// -- private lifecycle --------------------------------------

				h1_engine(const A& allocator, const ca::allocation block, const ca::http::engine_limits& limits) noexcept
				: _core{ca::http::impl::h1_core_over(block.data(), limits)}, _block{block}, _allocator{allocator} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				h1_engine(const self&) = delete;

				/* @DOC Takes other's connection; other is left over nothing. */
				h1_engine(self&& other) noexcept
				: _core{other._core}, _block{other._block}, _allocator{other._allocator} {

					 other._core = ca::http::impl::h1_core{};
					other._block = ca::allocation{nullptr, 0U};
				}

				/* @DOC An engine for one new connection, its memory from allocator.
				   errc::invalid_argument for limits too small to work with: under 64 bytes of head or
				   input, 512 of output, or no field. */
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

				/* @DOC Whether more input is of use now, and has room. */
				[[nodiscard]] auto wants_input(void) const noexcept -> bool {
					return _core.wants_input();
				}

				/* @DOC Whether the connection is over: close it. */
				[[nodiscard]] auto is_finished(void) const noexcept -> bool {
					return _core.is_finished();
				}

				/* @DOC The bytes to send to the peer. */
				[[nodiscard]] auto output(void) const noexcept -> ca::span<const char> {
					return _core.output();
				}


				// -- input --------------------------------------------------

				/* @DOC Copies as much of bytes as there is room for; returns how many. Less than all means
				   events are to be taken, or body bytes consumed, first; what comes after the last
				   request of a connection is never taken. */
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

				/* @DOC The peer ended its side of the connection. Requests received whole are still
				   answered. */
				auto receive_end(void) noexcept -> void {
					_core.receive_end();
				}

				/* @DOC What happened next, or nothing: more input, or a response, is needed. A failure is
				   a request that cannot be accepted (ca::http::status_of names the status); the answer to
				   it is already in output(), and the connection ends after it. */
				[[nodiscard]] auto next_event(void) noexcept -> ca::result<ca::optional<ca::http::event>> {
					return _core.next_event();
				}

				/* @DOC Gives back count bytes of body events: only then does their room take more, so a
				   caller that stops consuming stops the peer. */
				[[nodiscard]] auto consume(const ca::u64 stream, const ca::usz count) noexcept -> ca::result<void> {
					return _core.consume(stream, count);
				}


				// -- output -------------------------------------------------

				/* @DOC Writes a whole response. errc::no_space, nothing written, when it does not fit the
				   output buffer: begin, send and finish it instead. */
				[[nodiscard]] auto respond(const ca::u64 stream, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::sv::str body) noexcept -> ca::result<void> {
					return _core.respond(stream, status, fields, body, ca::sv::str{});
				}

				/* @DOC Writes the head of a response whose body is length bytes, or of unknown length. */
				[[nodiscard]] auto begin(const ca::u64 stream, const ca::u32 status, const ca::borrowed_slice<const ca::http::field> fields, const ca::optional<ca::u64> length = ca::nullopt) noexcept -> ca::result<void> {
					return _core.begin(stream, status, fields, length, ca::sv::str{});
				}

				/* @DOC Takes bytes of the body, up to the room there is; returns how many. */
				[[nodiscard]] auto send(const ca::u64 stream, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {
					return _core.send(stream, bytes);
				}

				/* @DOC Ends the body. errc::invalid_argument when fewer bytes than announced were sent. */
				[[nodiscard]] auto finish(const ca::u64 stream) noexcept -> ca::result<void> {
					return _core.finish(stream);
				}

				/* @DOC The first count bytes of output() went to the peer. */
				auto sent(const ca::usz count) noexcept -> void {
					_core.sent(count);
				}

				/* @DOC Ends the connection after the current exchange. */
				auto close_after(void) noexcept -> void {
					_core.close_after();
				}


				// -- cleanup ------------------------------------------------

				/* @DOC Gives the memory back; the engine is over nothing after. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					if (_block.data() != nullptr)
						_allocator.deallocate(_block, alignof(ca::http::field));
					_block = ca::allocation{nullptr, 0U};
					 _core = ca::http::impl::h1_core{};
					return ca::result<void>{};
				}

		}; // class h1_engine

	} // namespace http

} // namespace ca

#endif // ca_collections_http_h1_engine_hpp
