#ifndef ca_collections_http_event_kind_hpp
#define ca_collections_http_event_kind_hpp

#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- EVENT KIND -----------------------------------------------------

		/* @DOC What an engine reports: the head of a request, bytes of its body, the end of it (also
		   when it had no body). An exchange of a protocol with several at once may end alone, before
		   it was answered: cancelled by the peer, or refused by the engine, which told the peer. */
		enum class event_kind : ca::u8 {
			request,
			body,
			end,
			cancelled,
			refused,
		};

	} // namespace http

} // namespace ca

#endif // ca_collections_http_event_kind_hpp
