#ifndef ca_collections_http_engine_limits_hpp
#define ca_collections_http_engine_limits_hpp

#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- ENGINE LIMITS --------------------------------------------------

		/* @DOC What an engine accepts from a peer and holds for it. Memory per connection is
		   max_head + input_buffer + output_buffer bytes and max_fields fields, whatever the peer
		   sends.
		   - max_head: bytes of a request line and its fields; past it 431 (414 when the request line
		     alone is longer). Trailers of a chunked body share the limit.
		   - max_fields: fields of a request; past it 431.
		   - max_body: bytes of a request body; past it 413.
		   - input_buffer: body bytes held until consumed.
		   - output_buffer: response bytes held until sent. A response head up to half of it always
		     fits.
		   - max_streams: requests an HTTP/2 connection may have open at once.
		   - stream_buffer: input_buffer of each HTTP/2 request that has a body. A peer sends this much
		     per round trip at most, so it bounds the speed of an upload.
		   An HTTP/2 connection takes about 45 KiB more than the above, and each open request a block
		   the size of its head, plus stream_buffer when a body follows. */
		struct engine_limits final {
				using self = ca::http::engine_limits;

				ca::usz max_head{16384U}; // member-prefix: ignore
				ca::usz max_fields{100U}; // member-prefix: ignore
				ca::u64 max_body{1048576U}; // member-prefix: ignore
				ca::usz input_buffer{16384U}; // member-prefix: ignore
				ca::usz output_buffer{16384U}; // member-prefix: ignore
				ca::usz max_streams{100U}; // member-prefix: ignore
				ca::usz stream_buffer{65536U}; // member-prefix: ignore
		}; // struct engine_limits

	} // namespace http

} // namespace ca

#endif // ca_collections_http_engine_limits_hpp
