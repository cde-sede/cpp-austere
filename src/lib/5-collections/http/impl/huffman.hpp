#ifndef ca_collections_http_impl_huffman_hpp
#define ca_collections_http_impl_huffman_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- HUFFMAN ------------------------------------------------------------

	/* @DOC Decodes HPACK's Huffman code (RFC 7541, appendix B) into out, as much as room holds; size
	   is what the whole text takes. False when it is malformed: longer padding than a byte, or not
	   of ones, or the end symbol. */
	[[nodiscard]] auto huffman_decode(ca::span<const ca::byte> code, char* out, ca::usz room, ca::usz& size) noexcept -> bool;

} // namespace ca::http::impl

#endif // ca_collections_http_impl_huffman_hpp
