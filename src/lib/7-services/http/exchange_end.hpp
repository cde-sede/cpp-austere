#ifndef ca_services_http_exchange_end_hpp
#define ca_services_http_exchange_end_hpp

#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- EXCHANGE END ---------------------------------------------------

		/* @DOC How an exchange ended, for on_close:
		   - completed: the response was finished and handed to the connection, error answers to a
		     failed handler included. Whether the peer read it is not known.
		   - aborted: the handler gave up (exchange::abort, or a failure once its response had begun).
		   - refused: the rest of the request broke the protocol or a limit.
		   - peer_closed: the connection broke.
		   - timed_out: the peer stopped sending its body, or reading the response.
		   - stopped: the server was cleaned up. */
		enum class exchange_end : ca::u8 {
			completed,
			aborted,
			refused,
			peer_closed,
			timed_out,
			stopped,
		};

	} // namespace http

} // namespace ca

#endif // ca_services_http_exchange_end_hpp
