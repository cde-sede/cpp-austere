#ifndef ca_services_http_is_handler_hpp
#define ca_services_http_is_handler_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "7-services/http/exchange.hpp"
#include "7-services/http/exchange_end.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- IS HANDLER -----------------------------------------------------

		namespace impl {

			template <typename H>
			concept has_on_body = requires (H& handler, ca::http::exchange& x, const ca::span<const ca::byte> bytes) {
				{ handler.on_body(x, bytes) } -> ca::is_same<ca::result<void>>;
			};

			template <typename H>
			concept has_on_body_end = requires (H& handler, ca::http::exchange& x) {
				{ handler.on_body_end(x) } -> ca::is_same<ca::result<void>>;
			};

			template <typename H>
			concept has_on_writable = requires (H& handler, ca::http::exchange& x) {
				{ handler.on_writable(x) } -> ca::is_same<ca::result<void>>;
			};

			template <typename H>
			concept has_on_close = requires (H& handler, const ca::http::exchange_end why) {
				handler.on_close(why);
			};

			template <typename H>
			concept has_context = requires {
				typename H::context_type;
			};

		} // namespace impl


		/* @DOC What answers a request: an H is built for each, called as it comes, and dropped at the
		   end. Only on_request is required; each returns result<void>, except on_close.
		   - on_request(exchange&): the head is there.
		   - on_body(exchange&, span<const byte>): more of the body, to be consumed. Without it the body
		     is read and dropped.
		   - on_body_end(exchange&): the request is whole, also when it had no body. Not called once
		     the response is finished.
		   - on_writable(exchange&): there is room again after a send that took less than all.
		   - on_close(exchange_end): the last call, always made: H releases what it holds here.
		   A failure answers with its status (ca::http::refuse, 500 for other errors) when no response
		   has begun, and aborts the exchange otherwise.
		   With a type context_type, H is built from the context_type given to the server (a pointer to
		   the program's state, say); without, from nothing. */
		template <typename H>
		concept is_handler = requires (H& handler, ca::http::exchange& x) {
			{ handler.on_request(x) } -> ca::is_same<ca::result<void>>;
		};

	} // namespace http

} // namespace ca

#endif // ca_services_http_is_handler_hpp
