#ifndef ca_services_http_impl_client_connection_hpp
#define ca_services_http_impl_client_connection_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/net/ipv4_endpoint.hpp"
#include "5-collections/http/impl/h1_client_core.hpp"
#include "5-collections/http/response.hpp"
#include "5-collections/http/response_event.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/io/timer.hpp"
#include "6-resources/io/watcher.hpp"
#include "7-services/http/call.hpp"
#include "7-services/http/impl/client_tls.hpp"
#include "7-services/http/outgoing_request.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {

	class client_core;


	// -- CLIENT CONNECTION --------------------------------------------------

	/* @DOC One connection of a client to an endpoint: moves bytes between its socket and its engine,
	   turns the engine's events into calls of the handler, and keeps the time. It lives in one block,
	   from client_core, with the engine's buffers, and carries one call after another; between two it
	   waits, watched, for the peer to close it or for its time to pass.

	   Over TLS the bytes pass through a TLS engine of its own, a new one per socket. The end of the
	   socket is only the end of the response then when the server said so: anybody can cut one.

	   Everything goes through _advance, as in the server's connection: handlers are only called from
	   there, and a call only ends there or in on_timer and end. Ending a call gives the connection
	   back, or releases it, before the handler hears of it, so nothing here is touched after.

	   A connection kept from an earlier call may have been closed by the peer while the request was on
	   its way. When nothing came back and the request may be repeated, it goes out again, once, over a
	   new socket. */
	class client_connection final : public ca::io::watcher<ca::http::impl::client_connection>, public ca::io::timer<ca::http::impl::client_connection> {


		private:

			// -- private types ----------------------------------------------

			using self = ca::http::impl::client_connection;

			enum class wait : ca::u8 {
				nothing,
				connection,
				writer,
				head,
				body,
				next_call,
			};


			// -- private members --------------------------------------------

			ca::http::impl::client_core* _client;
			ca::http::call* _call;
			ca::http::impl::h1_client_core _engine;
			ca::http::impl::client_tls* _tls;
			ca::sys::ipv4_endpoint _endpoint;
			ca::i64 _due;
			ca::error _broken;
			int _fd;
			ca::u32 _slot;
			wait _waits;
			bool _connecting;
			bool _reused;
			bool _hung;
			bool _advancing;
			bool _called;
			bool _progressed;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC To endpoint, without a socket yet, its engine over buffers; tls is null for one in the
			   clear. */
			client_connection(ca::http::impl::client_core& client, void* buffers, ca::http::impl::client_tls* tls, ca::sys::ipv4_endpoint endpoint, ca::u32 slot) noexcept;

			client_connection(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			[[nodiscard]] auto slot(void) const noexcept -> ca::u32 {
				return _slot;
			}

			[[nodiscard]] auto endpoint(void) const noexcept -> ca::sys::ipv4_endpoint {
				return _endpoint;
			}

			/* @DOC The host the server is to prove it is; empty in the clear. */
			[[nodiscard]] auto host(void) const noexcept -> ca::sv::str {
				return _tls != nullptr ? _tls->host() : ca::sv::str{};
			}

			/* @DOC The call it carries, or null. */
			[[nodiscard]] auto current(void) const noexcept -> ca::http::call* {
				return _call;
			}

			/* @DOC Whether a callback of its call may be running. */
			[[nodiscard]] auto is_advancing(void) const noexcept -> bool {
				return _advancing;
			}

			/* @DOC When an idle one is given up. */
			[[nodiscard]] auto due(void) const noexcept -> ca::i64 {
				return _due;
			}

			[[nodiscard]] auto response(void) const noexcept -> const ca::http::response& {
				return _engine.response();
			}


			// -- calls ------------------------------------------------------

			/* @DOC Opens the socket: connecting, and watched. */
			[[nodiscard]] auto open(void) noexcept -> ca::result<void>;

			/* @DOC Writes request for c, which it carries from then on; its reactor does the rest. On
			   failure it carries nothing, and is to be released unless it is_ready(). */
			[[nodiscard]] auto take(ca::http::call& c, const ca::http::outgoing_request& request) noexcept -> ca::result<void>;

			/* @DOC Whether it could take a call. */
			[[nodiscard]] auto is_ready(void) const noexcept -> bool {
				return _call == nullptr && _engine.is_ready();
			}

			/* @DOC Whether an idle one may be used again, by a look at its socket: the peer may have
			   closed it, or sent what would pass for the next answer, since the reactor last ran. */
			[[nodiscard]] auto is_fresh(void) noexcept -> bool;

			/* @DOC Ends the call it carries with why, and is released. */
			auto end(ca::error why) noexcept -> void;

			/* @DOC Leaves the reactor and closes the socket: for client_core::release. */
			auto close(void) noexcept -> void;


			// -- reactor handlers -------------------------------------------

			auto on_readable(ca::io::reactor& r) noexcept -> void;

			auto on_writable(ca::io::reactor& r) noexcept -> void;

			auto on_hangup(ca::io::reactor& r) noexcept -> void;

			auto on_timer(ca::io::reactor& r) noexcept -> void;


			// -- call -------------------------------------------------------

			[[nodiscard]] auto send(ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz>;

			[[nodiscard]] auto finish(void) noexcept -> ca::result<void>;

			[[nodiscard]] auto consume(ca::usz count) noexcept -> ca::result<void>;

			auto abort(ca::error why) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			[[nodiscard]] auto _write_request(ca::http::call& c, const ca::http::outgoing_request& request) noexcept -> ca::result<void>;

			auto _advance(void) noexcept -> void;

			auto _continue(void) noexcept -> void;

			auto _dispatch_event(const ca::http::response_event& event) noexcept -> void;

			auto _check(const ca::result<void>& done) noexcept -> void;

			auto _read(void) noexcept -> void;

			auto _read_idle(void) noexcept -> void;

			[[nodiscard]] auto _decrypt(void) noexcept -> ca::result<void>;

			[[nodiscard]] auto _is_connecting(void) const noexcept -> bool;

			[[nodiscard]] auto _has_output(void) const noexcept -> bool;

			[[nodiscard]] auto _wants_input(void) const noexcept -> bool;

			[[nodiscard]] auto _flush(void) noexcept -> bool;

			auto _hang(void) noexcept -> void;

			[[nodiscard]] auto _reopen(void) noexcept -> ca::result<void>;

			auto _end_call(const ca::result<void>& done) noexcept -> void;

			auto _free_tail(ca::http::call& c) noexcept -> void;

			auto _call_soon(void) noexcept -> void;

			auto _wait(void) noexcept -> void;

	}; // class client_connection

} // namespace ca::http::impl

#endif // ca_services_http_impl_client_connection_hpp
