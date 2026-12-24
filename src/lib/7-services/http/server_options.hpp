#ifndef ca_services_http_server_options_hpp
#define ca_services_http_server_options_hpp

#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "5-collections/http/engine_limits.hpp"
#include "5-collections/tls/identity.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- SERVER OPTIONS -------------------------------------------------

		/* @DOC How a server treats its connections. Times are in nanoseconds.
		   - limits: what each connection may send and hold.
		   - tls: what the server proves itself with, from ca::tls::credentials, which outlive it; it
		     then speaks HTTPS only. Without one it speaks HTTP.
		   - http2: whether HTTP/2 is spoken too, to clients that ask for it: by TLS (ALPN), or by
		     starting with it on a connection in the clear.
		   - max_connections: connections at once; more wait in the listening queue.
		   - reuse_port: lets several servers, one per thread, listen on the same endpoint, the system
		     sharing the connections out.
		   - idle_timeout: between two requests of a connection.
		   - head_timeout: for a whole request head, from its first byte, and for a TLS handshake.
		   - body_timeout: between two pieces of a body, while the handler wants more.
		   - write_timeout: between two pieces of a response the peer reads.
		   - linger_timeout: for the peer to close once the server did.
		   A handler may take any time to answer. */
		struct server_options final {
				using self = ca::http::server_options;

				ca::http::engine_limits limits{}; // member-prefix: ignore
				ca::tls::identity tls{}; // member-prefix: ignore
				bool http2{true}; // member-prefix: ignore
				ca::u32 max_connections{1024U}; // member-prefix: ignore
				bool reuse_port{false}; // member-prefix: ignore
				ca::i64 idle_timeout{60000000000}; // member-prefix: ignore
				ca::i64 head_timeout{10000000000}; // member-prefix: ignore
				ca::i64 body_timeout{30000000000}; // member-prefix: ignore
				ca::i64 write_timeout{30000000000}; // member-prefix: ignore
				ca::i64 linger_timeout{2000000000}; // member-prefix: ignore
		}; // struct server_options

	} // namespace http

} // namespace ca

#endif // ca_services_http_server_options_hpp
