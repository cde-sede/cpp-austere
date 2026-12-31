#ifndef ca_collections_encode_base64_alphabet_hpp
#define ca_collections_encode_base64_alphabet_hpp

#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- BASE64 ALPHABET ----------------------------------------------------

	/* @DOC Which base64 of RFC 4648: standard, with + and / and padded with = to a multiple of
	   four (section 4: MIME, PEM, HTTP basic authorization); or url, with - and _ and no
	   padding (section 5: URLs, file names, JWT). */
	enum class base64_alphabet : ca::u8 {
		standard,
		url,
	}; // enum class base64_alphabet

} // namespace ca

#endif // ca_collections_encode_base64_alphabet_hpp
