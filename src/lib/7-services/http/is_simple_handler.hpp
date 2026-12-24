#ifndef ca_services_http_is_simple_handler_hpp
#define ca_services_http_is_simple_handler_hpp

#include "1-primitives/traits/is_same.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "7-services/http/exchange.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- IS SIMPLE HANDLER ----------------------------------------------

		namespace impl {

			template <typename F>
			concept has_body_parameter = requires (F& f, ca::http::exchange& x, const ca::sv::str body) {
				{ f(x, body) } -> ca::is_same<ca::result<void>>;
			};

			template <typename F>
			concept has_no_body_parameter = requires (F& f, ca::http::exchange& x) {
				{ f(x) } -> ca::is_same<ca::result<void>>;
			};

		} // namespace impl


		/* @DOC A function that answers whole requests, for serve and make_simple: f(exchange&) or
		   f(exchange&, sv::str body), returning result<void>. It answers with one respond before it
		   returns, or fails with the status to send (`return ca::http::refuse(404U);`). */
		template <typename F>
		concept is_simple_handler = ca::http::impl::has_body_parameter<F> || ca::http::impl::has_no_body_parameter<F>;

	} // namespace http

} // namespace ca

#endif // ca_services_http_is_simple_handler_hpp
