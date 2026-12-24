#ifndef ca_services_http_impl_default_client_options_hpp
#define ca_services_http_impl_default_client_options_hpp

#include "7-services/http/client_options.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- DEFAULT CLIENT OPTIONS ---------------------------------------------

	/* @DOC The options of a client given none. */
	inline constexpr ca::http::client_options DEFAULT_CLIENT_OPTIONS{};

	/* @DOC The options of a fetch given none: a response is held in memory, so its body has a limit,
	   16 MiB. */
	inline constexpr ca::http::client_options DEFAULT_FETCH_OPTIONS{.limits = {.max_body = 16777216U}};

} // namespace ca::http::impl

#endif // ca_services_http_impl_default_client_options_hpp
