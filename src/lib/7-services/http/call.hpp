#ifndef ca_services_http_call_hpp
#define ca_services_http_call_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/response.hpp"
#include "6-resources/io/reactor.hpp"
#include "7-services/http/call_id.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- CALL -----------------------------------------------------------

		namespace impl {
			class client_connection;
			class client_core;
		} // namespace impl


		/* @DOC One request of a client and the response to it, as a handler sees them: ca::http::exchange
		   for the other side. It exists, at the same address, until the handler's on_close: keep its
		   address, or its id(), to go on later, from a timer, a task or another watcher of the same
		   reactor. In on_close itself it is over: every method fails, and there is no response left.

		   Used on the reactor's thread only. Another thread posts a task that calls client::find. */
		class call final {


			private:

				// -- friends ------------------------------------------------

				friend class ca::http::impl::client_connection;
				friend class ca::http::impl::client_core;


				// -- private types ------------------------------------------

				using self = ca::http::call;


				// -- private members ----------------------------------------

				ca::http::impl::client_core* _client;
				ca::http::impl::client_connection* _connection;
				void* _handler;
				ca::http::call_id _id;
				ca::u64 _stream;
				ca::i64 _deadline;
				char* _tail;
				ca::usz _tail_size;
				ca::usz _tail_at;
				ca::error _why;
				bool _has_tail;
				bool _wants_room;
				bool _aborted;


				// -- private lifecycle --------------------------------------

				/* One of client, its handler to be built at handler, over at deadline. */
				call(ca::http::impl::client_core& client, void* const handler, const ca::http::call_id id, const ca::i64 deadline) noexcept
				: _client{&client}, _connection{nullptr}, _handler{handler}, _id{id}, _stream{0U}, _deadline{deadline}, _tail{nullptr}, _tail_size{0U}, _tail_at{0U}, _why{}, _has_tail{false}, _wants_room{false}, _aborted{false} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				call(const self&) = delete;


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;


				// -- accessors ----------------------------------------------

				/* @DOC The response's head, from on_response on; its views last as long as the call. Status
				   0 before. */
				[[nodiscard]] auto response(void) const noexcept -> const ca::http::response&;

				/* @DOC response().status(). */
				[[nodiscard]] auto status(void) const noexcept -> ca::u32;

				/* @DOC The value of the response's first field called name, in any case. */
				[[nodiscard]] auto field(ca::sv::str name) const noexcept -> ca::optional<ca::sv::str>;

				/* @DOC Its name past this thread or its end. */
				[[nodiscard]] auto id(void) const noexcept -> ca::http::call_id {
					return _id;
				}

				/* @DOC The reactor it runs on. */
				[[nodiscard]] auto reactor(void) const noexcept -> ca::io::reactor&;


				// -- request body -------------------------------------------

				/* @DOC For a streamed request: takes as much of bytes as the connection has room for,
				   copied, and returns how much. After less than all, on_writable is called once there is
				   room again. */
				[[nodiscard]] auto send(ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz>;

				/* @DOC Ends a streamed request; errc::invalid_argument when it is shorter than announced,
				   or for one that is not streamed. */
				[[nodiscard]] auto finish(void) noexcept -> ca::result<void>;


				// -- response body ------------------------------------------

				/* @DOC Gives back count of the bytes on_body got: their room takes more of the body only
				   then, so not calling it holds the peer back, and on_body_end waits for the last of
				   them. The bytes stay valid until all those received are consumed.
				   errc::invalid_argument past what was received. */
				[[nodiscard]] auto consume(ca::usz count) noexcept -> ca::result<void>;


				// -- ending -------------------------------------------------

				/* @DOC Gives the call up, and its connection: on_close gets errc::connection_aborted. */
				auto abort(void) noexcept -> void;

		}; // class call

	} // namespace http

} // namespace ca

#endif // ca_services_http_call_hpp
