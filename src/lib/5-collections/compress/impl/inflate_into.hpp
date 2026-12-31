#ifndef ca_collections_compress_impl_inflate_into_hpp
#define ca_collections_compress_impl_inflate_into_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/compress/impl/byte_sink.hpp"
#include "5-collections/compress/wrapper.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- INFLATE INTO -------------------------------------------------------

	namespace impl {

		/* @DOC Decompresses input, DEFLATE data in wrapper, into the block of sink, grown as needed
		   and never past limit bytes; returns how many bytes the data is, which the block may
		   exceed. Every member of a gzip input is decompressed, one after the other. Two-level
		   Huffman tables on the stack (13 KiB), a 64-bit bit buffer; nothing allocated but
		   through sink. errc::protocol_error when input is not what wrapper says, is cut short,
		   is corrupt (a checksum that does not match included) or goes on after its end;
		   errc::no_space when the data is longer than limit; errc::not_supported for a zlib
		   stream that needs a preset dictionary; or what sink failed with. */
		[[nodiscard]] auto inflate_into(ca::span<const ca::byte> input, ca::compress::wrapper wrapper, ca::usz limit, ca::impl::byte_sink sink) noexcept -> ca::result<ca::usz>;

	} // namespace impl

} // namespace ca

#endif // ca_collections_compress_impl_inflate_into_hpp
