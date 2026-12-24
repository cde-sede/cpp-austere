#ifndef ca_services_http_serve_hpp
#define ca_services_http_serve_hpp

#include "2-vocabulary/result.hpp"
#include "3-system/net/ipv4_endpoint.hpp"
#include "6-resources/io/reactor.hpp"
#include "7-services/http/impl/default_options.hpp"
#include "7-services/http/is_simple_handler.hpp"
#include "7-services/http/make_simple.hpp"
#include "7-services/http/server_options.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- SERVE ----------------------------------------------------------

		/* @DOC Answers requests on endpoint with f, on this thread, for as long as the program runs:
		   the whole server of a small program. Returns only the error that stopped it, or could not
		   start it. */
		template <ca::http::is_simple_handler F>
		[[nodiscard]] auto serve(const ca::sys::ipv4_endpoint endpoint, F&& f, const ca::http::server_options& options = ca::http::impl::DEFAULT_OPTIONS) noexcept -> ca::result<void> {

			auto reactor = ca::io::reactor::make();
			if (!reactor) [[unlikely]]
				return reactor.propagate();
			auto server = ca::http::make_simple(*reactor, endpoint, f, options);
			if (!server) [[unlikely]] {
				(void)reactor->cleanup();
				return server.propagate();
			}
			ca::result<void> done = server->start();
			if (done)
				done = reactor->run();
			const auto stopped = server->cleanup();
			const auto closed = reactor->cleanup();
			if (!done)
				return done;
			return stopped ? closed : stopped;
		}

	} // namespace http

} // namespace ca

#endif // ca_services_http_serve_hpp
