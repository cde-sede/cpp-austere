#ifndef ca_services_http_is_reply_function_hpp
#define ca_services_http_is_reply_function_hpp

#include "2-vocabulary/result.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "7-services/http/reply.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- IS REPLY FUNCTION ----------------------------------------------

		/* @DOC A function that takes whole responses, for buffered_call: f(result<reply<A>>&), the reply,
		   whatever its status, or why there is none. It moves the reply out to keep it; one left there
		   is cleaned up after. */
		template <typename F, typename A = ca::heap>
		concept is_reply_function = requires (F& f, ca::result<ca::http::reply<A>>& outcome) {
			f(outcome);
		};

	} // namespace http

} // namespace ca

#endif // ca_services_http_is_reply_function_hpp
