#ifndef ca_services_http_impl_context_of_hpp
#define ca_services_http_impl_context_of_hpp

#include "7-services/http/is_handler.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- CONTEXT OF ---------------------------------------------------------

	/* @DOC The context of handlers that have none. */
	struct no_context final {
			using self = ca::http::impl::no_context;
	}; // struct no_context

	template <typename H>
	struct context_type_of final {
			using self = ca::http::impl::context_type_of<H>;
			using type = ca::http::impl::no_context;
	}; // struct context_type_of

	template <ca::http::impl::has_context H>
	struct context_type_of<H> final {
			using self = ca::http::impl::context_type_of<H>;
			using type = typename H::context_type;
	}; // struct context_type_of

	/* @DOC H::context_type, or no_context. */
	template <typename H>
	using context_of = typename ca::http::impl::context_type_of<H>::type;

} // namespace ca::http::impl

#endif // ca_services_http_impl_context_of_hpp
