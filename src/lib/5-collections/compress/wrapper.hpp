#ifndef ca_collections_compress_wrapper_hpp
#define ca_collections_compress_wrapper_hpp

#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	/* @DOC Lossless compression: DEFLATE, bare or as gzip and zlib wrap it. */
	namespace compress {


		// -- WRAPPER --------------------------------------------------------

		/* @DOC What surrounds the DEFLATE data (RFC 1951) of deflate and inflate.
		   - none: nothing, the bare stream: what zip entries and PNG chunks hold inside their own
		     framing. No checksum.
		   - zlib: two bytes before, the Adler-32 of the data after (RFC 1950): HTTP's `deflate`
		     content coding, PNG, git objects.
		   - gzip: a ten-byte header, the CRC-32 and the length of the data after (RFC 1952):
		     `.gz` files, HTTP's `gzip` content coding. */
		enum class wrapper : ca::u8 {
			none,
			zlib,
			gzip
		}; // enum wrapper

	} // namespace compress

} // namespace ca

#endif // ca_collections_compress_wrapper_hpp
