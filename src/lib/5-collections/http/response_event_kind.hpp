#ifndef ca_collections_http_response_event_kind_hpp
#define ca_collections_http_response_event_kind_hpp

#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- RESPONSE EVENT KIND --------------------------------------------

		/* @DOC What the engine of a client reports: the head of the response, bytes of its body, the
		   end of it (also when it had no body), once every byte before it is consumed. */
		enum class response_event_kind : ca::u8 {
			response,
			body,
			end,
		};

	} // namespace http

} // namespace ca

#endif // ca_collections_http_response_event_kind_hpp
