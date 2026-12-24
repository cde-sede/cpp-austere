#ifndef ca_services_http_is_call_handler_hpp
#define ca_services_http_is_call_handler_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "7-services/http/call.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- IS CALL HANDLER ------------------------------------------------

		namespace impl {

			template <typename H>
			concept has_call_on_body = requires (H& handler, ca::http::call& c, const ca::span<const ca::byte> bytes) {
				{ handler.on_body(c, bytes) } -> ca::is_same<ca::result<void>>;
			};

			template <typename H>
			concept has_call_on_body_end = requires (H& handler, ca::http::call& c) {
				{ handler.on_body_end(c) } -> ca::is_same<ca::result<void>>;
			};

			template <typename H>
			concept has_call_on_writable = requires (H& handler, ca::http::call& c) {
				{ handler.on_writable(c) } -> ca::is_same<ca::result<void>>;
			};

			template <typename H>
			concept has_call_on_close = requires (H& handler, const ca::result<void>& done) {
				handler.on_close(done);
			};

		} // namespace impl


		/* @DOC What follows a call: an H is built for each, called as it goes, and dropped at the end.
		   Only on_response is required; each returns result<void>, except on_close.
		   - on_writable(call&): for a streamed request, its body may be sent; again when there is room
		     after a send that took less than all.
		   - on_response(call&): the head of the response is there, whatever its status.
		   - on_body(call&, span<const byte>): more of the body, to be consumed. Without it the body is
		     read and dropped.
		   - on_body_end(call&): the response is whole, also when it had no body.
		   - on_close(const result<void>&): the last call, always made: H releases what it holds here.
		     Ok when the response came whole, otherwise why it did not: errc::connection_refused,
		     errc::timed_out, errc::connection_reset (the peer left), errc::protocol_error,
		     errc::no_space (over a limit), errc::connection_aborted (abort, or client::cleanup), the
		     error of a callback. The connection is free by then: it may start the next call.
		   A callback that fails ends the call, and its connection, with that error.
		   With a type context_type, H is built from the context_type given to client::start; without,
		   from nothing. */
		template <typename H>
		concept is_call_handler = requires (H& handler, ca::http::call& c) {
			{ handler.on_response(c) } -> ca::is_same<ca::result<void>>;
		};

	} // namespace http

} // namespace ca

#endif // ca_services_http_is_call_handler_hpp
