#ifndef ca_services_http_make_simple_hpp
#define ca_services_http_make_simple_hpp

#include "2-vocabulary/result.hpp"
#include "3-system/net/ipv4_endpoint.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "6-resources/io/reactor.hpp"
#include "7-services/http/buffered_handler.hpp"
#include "7-services/http/impl/default_options.hpp"
#include "7-services/http/is_simple_handler.hpp"
#include "7-services/http/server.hpp"
#include "7-services/http/server_options.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- MAKE SIMPLE ----------------------------------------------------

		/* @DOC A server calling f for each request, its body gathered, on a reactor of the caller's:
		   start() it as any other. f stays where it is until the server is cleaned up. Bodies are
		   held in memory: at most limits.max_body bytes each, max_connections at once. */
		template <ca::http::is_simple_handler F>
		[[nodiscard]] auto make_simple(ca::io::reactor& reactor, const ca::sys::ipv4_endpoint endpoint, F& f, const ca::http::server_options& options = ca::http::impl::DEFAULT_OPTIONS) noexcept -> ca::result<ca::http::server<ca::http::buffered_handler<F>>> {
			return ca::http::server<ca::http::buffered_handler<F>>::make(reactor, endpoint, {&f, ca::heap{}}, options);
		}

	} // namespace http

} // namespace ca

#endif // ca_services_http_make_simple_hpp
