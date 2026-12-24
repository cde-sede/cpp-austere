#ifndef ca_services_http_impl_connection_hpp
#define ca_services_http_impl_connection_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/event.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/tls/impl/engine_core.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/io/timer.hpp"
#include "6-resources/io/watcher.hpp"
#include "7-services/http/exchange.hpp"
#include "7-services/http/exchange_end.hpp"
#include "7-services/http/exchange_id.hpp"
#include "7-services/http/impl/protocol.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {

	class server_core;


	// -- CONNECTION ---------------------------------------------------------

	/* @DOC One accepted socket: moves bytes between it and its engine, turns the engine's events
	   into calls of the handlers, and keeps the time. Lives in one block, from server_core, with
	   the buffers of an HTTP/1 engine and the handler of its one exchange; when the peer turns out to
	   speak HTTP/2, that engine takes the same buffers and a block more, and each exchange lives
	   with its handler in the block of its stream.

	   Everything goes through _advance, which runs until neither the engine, the handlers nor the
	   socket can go on. Handlers are only called from there, and exchanges and the connection only
	   end there: what a handler calls marks what is to be done. A call from outside a callback
	   schedules the connection's own timer at once to get there. */
	class connection final : public ca::io::watcher<ca::http::impl::connection>, public ca::io::timer<ca::http::impl::connection> {


		private:

			// -- private types ----------------------------------------------

			using self = ca::http::impl::connection;

			enum class wait : ca::u8 {
				nothing,
				request,
				head,
				body,
				reader,
				goodbye,
			};


			// -- private members --------------------------------------------

			ca::http::impl::server_core* _server;
			void* _handler;
			ca::http::exchange _exchange;
			ca::http::impl::protocol _engine;
			ca::tls::impl::engine_core* _tls;
			void* _buffers;
			ca::i64 _due;
			ca::u64 _timed;
			ca::usz _turn;
			int _fd;
			ca::u32 _slot;
			ca::u32 _serial;
			wait _waits;
			bool _undecided;
			bool _advancing;
			bool _called;
			bool _progressed;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Over socket fd, HTTP/1's handlers built at handler and its engine over buffers; tls is
			   null for one in the clear, and cleaned up by end. */
			connection(ca::http::impl::server_core& server, void* handler, void* buffers, ca::tls::impl::engine_core* tls, int fd, ca::u32 slot, ca::u32 serial) noexcept;

			connection(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			/* @DOC The exchange stream, or null when it ended. */
			[[nodiscard]] auto exchange_of(ca::u64 stream) noexcept -> ca::http::exchange*;

			[[nodiscard]] auto id(const ca::http::exchange& x) const noexcept -> ca::http::exchange_id {
				return ca::http::exchange_id{_slot, _serial, x._stream};
			}

			[[nodiscard]] auto slot(void) const noexcept -> ca::u32 {
				return _slot;
			}

			[[nodiscard]] auto is_advancing(void) const noexcept -> bool {
				return _advancing;
			}

			[[nodiscard]] auto reactor(void) const noexcept -> ca::io::reactor&;

			[[nodiscard]] auto request(const ca::http::exchange& x) const noexcept -> const ca::http::request& {
				return _engine.request(x._stream);
			}

			[[nodiscard]] auto is_secure(void) const noexcept -> bool {
				return _tls != nullptr;
			}

			[[nodiscard]] auto is_begun(const ca::http::exchange& x) const noexcept -> bool {
				return _engine.response_begun(x._stream);
			}

			[[nodiscard]] auto is_finished(const ca::http::exchange& x) const noexcept -> bool {
				return x._has_tail || _engine.response_done(x._stream);
			}


			// -- reactor handlers -------------------------------------------

			/* @DOC Starts: watched, and timed. */
			[[nodiscard]] auto start(void) noexcept -> ca::result<void>;

			auto on_readable(ca::io::reactor& r) noexcept -> void;

			auto on_writable(ca::io::reactor& r) noexcept -> void;

			auto on_hangup(ca::io::reactor& r) noexcept -> void;

			auto on_timer(ca::io::reactor& r) noexcept -> void;


			// -- exchange ---------------------------------------------------

			[[nodiscard]] auto consume(ca::http::exchange& x, ca::usz count) noexcept -> ca::result<void>;

			[[nodiscard]] auto respond(ca::http::exchange& x, ca::u32 status, ca::borrowed_slice<const ca::http::field> fields, ca::sv::str body) noexcept -> ca::result<void>;

			[[nodiscard]] auto begin(ca::http::exchange& x, ca::u32 status, ca::borrowed_slice<const ca::http::field> fields, ca::optional<ca::u64> length) noexcept -> ca::result<void>;

			[[nodiscard]] auto send(ca::http::exchange& x, ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz>;

			[[nodiscard]] auto finish(ca::http::exchange& x) noexcept -> ca::result<void>;

			auto abort(ca::http::exchange& x) noexcept -> void;


			// -- ending -----------------------------------------------------

			/* @DOC Ends once the current exchange is answered; now when there is none. */
			auto close_after(void) noexcept -> void;

			/* @DOC Ends now: on_close, then the socket and the memory. The connection is gone after. */
			auto end(ca::http::exchange_end why) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			auto _advance(void) noexcept -> void;

			[[nodiscard]] auto _read(void) noexcept -> bool;

			[[nodiscard]] auto _decrypt(void) noexcept -> bool;

			[[nodiscard]] auto _has_output(void) const noexcept -> bool;

			[[nodiscard]] auto _wants_input(void) const noexcept -> bool;

			[[nodiscard]] auto _flush(void) noexcept -> ca::result<ca::usz>;

			[[nodiscard]] auto _choose_protocol(void) noexcept -> bool;

			[[nodiscard]] auto _upgrade(void) noexcept -> bool;

			[[nodiscard]] auto _count(void) const noexcept -> ca::usz;

			[[nodiscard]] auto _at(ca::usz index) noexcept -> ca::http::exchange&;

			auto _settle(void) noexcept -> void;

			[[nodiscard]] auto _can_continue(void) noexcept -> bool;

			auto _continue(ca::http::exchange& x) noexcept -> void;

			auto _sweep(void) noexcept -> void;

			auto _dispatch_event(const ca::http::event& event) noexcept -> void;

			auto _open(ca::u64 stream) noexcept -> ca::http::exchange&;

			auto _check(ca::http::exchange& x, const ca::result<void>& done) noexcept -> void;

			auto _close(ca::http::exchange& x, ca::http::exchange_end why) noexcept -> void;

			auto _close_all(ca::http::exchange_end why) noexcept -> void;

			auto _free_tail(ca::http::exchange& x) noexcept -> void;

			[[nodiscard]] auto _is_stalled(void) noexcept -> bool;

			[[nodiscard]] static auto _allocate(void* connection, ca::usz size) noexcept -> void*;

			static auto _deallocate(void* connection, void* block, ca::usz size) noexcept -> void;

			auto _call_soon(void) noexcept -> void;

			auto _wait(void) noexcept -> void;

			auto _wait_until(wait what, ca::i64 due) noexcept -> void;

			auto _say_goodbye(void) noexcept -> void;

	}; // class connection

} // namespace ca::http::impl

#endif // ca_services_http_impl_connection_hpp
