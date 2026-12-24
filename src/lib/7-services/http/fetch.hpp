#ifndef ca_services_http_fetch_hpp
#define ca_services_http_fetch_hpp

#include "2-vocabulary/result.hpp"
#include "3-system/net/ipv4_endpoint.hpp"
#include "7-services/http/client_options.hpp"
#include "7-services/http/impl/default_client_options.hpp"
#include "7-services/http/outgoing_request.hpp"
#include "7-services/http/reply.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- FETCH ----------------------------------------------------------

		/* @DOC Sends request to endpoint and waits for the whole response, whatever its status: the
		   whole client of a small program. The thread does nothing else meanwhile, and the connection
		   is closed after; for several calls at once or in a row, give a client buffered_call or a
		   handler. A body over limits.max_body, 16 MiB unless set, is errc::no_space. The reply is the
		   caller's to clean up. */
		[[nodiscard]] auto fetch(ca::sys::ipv4_endpoint endpoint, const ca::http::outgoing_request& request, const ca::http::client_options& options = ca::http::impl::DEFAULT_FETCH_OPTIONS) noexcept -> ca::result<ca::http::reply<>>;

	} // namespace http

} // namespace ca

#endif // ca_services_http_fetch_hpp
