#ifndef ca_services_http_exchange_hpp
#define ca_services_http_exchange_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/request.hpp"
#include "6-resources/io/reactor.hpp"
#include "7-services/http/exchange_id.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- EXCHANGE -------------------------------------------------------

		namespace impl {
			class connection;
		} // namespace impl


		/* @DOC One request and the response to it, as a handler sees them. It exists, at the same
		   address, until the handler's on_close: keep its address, or its id(), to answer later, from
		   a timer, a task or another watcher of the same reactor. What it sends leaves once the
		   current callback returns, or in the reactor's next round when called from elsewhere.

		   Used on the reactor's thread only. Another thread posts a task that calls server::find. */
		class exchange final {


			private:

				// -- friends ------------------------------------------------

				friend class ca::http::impl::connection;


				// -- private types ------------------------------------------

				using self = ca::http::exchange;


				// -- private members ----------------------------------------

				ca::http::impl::connection* _connection;
				void* _handler;
				ca::u64 _stream;
				char* _tail;
				ca::usz _tail_size;
				ca::usz _tail_at;
				bool _open;
				bool _has_tail;
				bool _wants_room;
				bool _aborted;


				// -- private lifecycle --------------------------------------

				/* A new one of connection, its handler to be built at handler. */
				constexpr exchange(ca::http::impl::connection* const connection, void* const handler, const ca::u64 stream) noexcept
				: _connection{connection}, _handler{handler}, _stream{stream}, _tail{nullptr}, _tail_size{0U}, _tail_at{0U}, _open{false}, _has_tail{false}, _wants_room{false}, _aborted{false} {
				}


			public:

				// -- public lifecycle ---------------------------------------

				exchange(const self&) = delete;


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;


				// -- accessors ----------------------------------------------

				/* @DOC The request's head; its views last as long as the exchange. */
				[[nodiscard]] auto request(void) const noexcept -> const ca::http::request&;

				/* @DOC request().method(). */
				[[nodiscard]] auto method(void) const noexcept -> ca::sv::str;

				/* @DOC request().path(). */
				[[nodiscard]] auto path(void) const noexcept -> ca::sv::str;

				/* @DOC request().query(). */
				[[nodiscard]] auto query(void) const noexcept -> ca::sv::str;

				/* @DOC request().authority(). */
				[[nodiscard]] auto authority(void) const noexcept -> ca::sv::str;

				/* @DOC The value of the request's first field called name, in any case. */
				[[nodiscard]] auto field(ca::sv::str name) const noexcept -> ca::optional<ca::sv::str>;

				/* @DOC Its name past this thread or its end. */
				[[nodiscard]] auto id(void) const noexcept -> ca::http::exchange_id;

				/* @DOC The reactor it runs on. */
				[[nodiscard]] auto reactor(void) const noexcept -> ca::io::reactor&;

				/* @DOC Whether it goes over TLS. */
				[[nodiscard]] auto is_secure(void) const noexcept -> bool;

				/* @DOC Whether a response head was written: a failing handler no longer gets one sent. */
				[[nodiscard]] auto is_begun(void) const noexcept -> bool;

				/* @DOC Whether the response is complete. */
				[[nodiscard]] auto is_finished(void) const noexcept -> bool;


				// -- request body -------------------------------------------

				/* @DOC Gives back count of the bytes on_body got: their room takes more of the body only
				   then, so not calling it holds the peer back. The bytes stay valid until all those
				   received are consumed. errc::invalid_argument past what was received. */
				[[nodiscard]] auto consume(ca::usz count) noexcept -> ca::result<void>;


				// -- response -----------------------------------------------

				/* @DOC Answers with a whole response: status, 200 to 999, the fields given, and body,
				   copied. What does not fit the connection's buffer waits in memory of the server's
				   allocator. A date and the framing fields are added; giving a framing field
				   (content-length, transfer-encoding, connection, ...) or a field with a line break
				   fails with errc::invalid_argument, like a second response. */
				[[nodiscard]] auto respond(ca::u32 status, ca::borrowed_slice<const ca::http::field> fields, ca::sv::str body) noexcept -> ca::result<void>;

				[[nodiscard]] auto respond(ca::u32 status, ca::sv::str body = "") noexcept -> ca::result<void>;

				/* @DOC Writes the head of a response sent in pieces, of length bytes, or of unknown length.
				   errc::no_space when the fields do not fit the connection's buffer. */
				[[nodiscard]] auto begin(ca::u32 status, ca::borrowed_slice<const ca::http::field> fields, ca::optional<ca::u64> length = ca::nullopt) noexcept -> ca::result<void>;

				/* @DOC Takes as much of bytes as the connection has room for, copied, and returns how much.
				   After less than all, on_writable is called once there is room again. */
				[[nodiscard]] auto send(ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz>;

				/* @DOC Ends the response begun; errc::invalid_argument when it is shorter than announced. */
				[[nodiscard]] auto finish(void) noexcept -> ca::result<void>;

				/* @DOC Gives the exchange up: the peer sees it break, with the connection in HTTP/1, alone in
				   HTTP/2. */
				auto abort(void) noexcept -> void;

		}; // class exchange

	} // namespace http

} // namespace ca

#endif // ca_services_http_exchange_hpp
