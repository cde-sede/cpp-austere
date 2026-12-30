#ifndef ca_services_http_outgoing_request_hpp
#define ca_services_http_outgoing_request_hpp

#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/field.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- OUTGOING REQUEST -----------------------------------------------

		/* @DOC What a client is to ask, borrowed for the time of the call that takes it: write it in
		   place, `client.start(endpoint, {.method = "POST", .target = "/new", .body = text})`.
		   - method: any but CONNECT.
		   - target: the path and the query, percent-encoded already: "/a?b=c".
		   - authority: the host the request is for, with its port when it is not 80, or 443 over TLS;
		     the endpoint's address when empty. Over TLS the server has to prove it is that host.
		   - fields: header fields. Naming one that frames the message (host, content-length,
		     transfer-encoding, connection, ...) is errc::invalid_argument.
		   - body: the whole body, copied.
		   - streamed: the handler sends the body instead, from on_writable, and body is empty.
		   - length: how long a streamed body is, when known. */
		struct outgoing_request final {
				using self = ca::http::outgoing_request;

				ca::sv::str method{"GET"}; // member-prefix: ignore
				ca::sv::str target{"/"}; // member-prefix: ignore
				ca::sv::str authority{}; // member-prefix: ignore
				ca::borrowed_slice<const ca::http::field> fields{}; // member-prefix: ignore
				ca::sv::str body{}; // member-prefix: ignore
				bool streamed{false}; // member-prefix: ignore
				ca::optional<ca::u64> length{ca::nullopt}; // member-prefix: ignore
		}; // struct outgoing_request

	} // namespace http

} // namespace ca

#endif // ca_services_http_outgoing_request_hpp
