#ifndef ca_services_http_client_options_hpp
#define ca_services_http_client_options_hpp

#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/limits.hpp"
#include "5-collections/http/engine_limits.hpp"
#include "5-collections/tls/trust.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- CLIENT OPTIONS -------------------------------------------------

		/* @DOC How a client treats its connections. Times are in nanoseconds, negative for no limit;
		   past one, the call ends with errc::timed_out.
		   - limits: what each response may send and hold. Bodies have no limit unless given one: a
		     handler takes them in pieces.
		   - tls: whom to trust, from ca::tls::roots, which outlive the client; it then speaks HTTPS
		     only, to servers whose certificate is for the host of the request's authority. Without
		     one it speaks HTTP.
		   - max_connections: connections at once, so calls at once, idle ones included; an idle one
		     makes room for a call to another endpoint.
		   - connect_timeout: for the connection to be made, its TLS handshake included.
		   - write_timeout: between two pieces of a request the peer reads.
		   - response_timeout: from the request sent to the whole head of the response.
		   - body_timeout: between two pieces of a body, while the handler wants more.
		   - total_timeout: for a whole call.
		   - idle_timeout: how long a connection is kept for a next call to its endpoint; 0 keeps none. */
		struct client_options final {
				using self = ca::http::client_options;

				ca::http::engine_limits limits{.max_body = ca::limits<ca::u64>::max()}; // member-prefix: ignore
				ca::tls::trust tls{}; // member-prefix: ignore
				ca::u32 max_connections{64U}; // member-prefix: ignore
				ca::i64 connect_timeout{10000000000}; // member-prefix: ignore
				ca::i64 write_timeout{30000000000}; // member-prefix: ignore
				ca::i64 response_timeout{60000000000}; // member-prefix: ignore
				ca::i64 body_timeout{30000000000}; // member-prefix: ignore
				ca::i64 total_timeout{-1}; // member-prefix: ignore
				ca::i64 idle_timeout{30000000000}; // member-prefix: ignore
		}; // struct client_options

	} // namespace http

} // namespace ca

#endif // ca_services_http_client_options_hpp
