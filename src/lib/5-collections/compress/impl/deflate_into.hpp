#ifndef ca_collections_compress_impl_deflate_into_hpp
#define ca_collections_compress_impl_deflate_into_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/compress/impl/byte_sink.hpp"
#include "5-collections/compress/wrapper.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DEFLATE INTO -------------------------------------------------------

	namespace impl {

		/* @DOC Bytes of working memory deflate_into needs, aligned for a ca::u32: the hash table
		   and chains of the last 32 KiB of input, and the symbols of the block being made. */
		inline constexpr ca::usz DEFLATE_SCRATCH = 327680U;

		/* @DOC Compresses input as DEFLATE data in wrapper, into the block of sink, grown as
		   needed; returns how many bytes that is, which the block may exceed. scratch is
		   DEFLATE_SCRATCH bytes of working memory, its contents of no matter before or after.
		   LZ77 with hash chains over three bytes and a lazy match, then for every 32768 symbols
		   the cheapest of a stored block, fixed codes and codes made for the block. The same
		   input gives the same bytes everywhere. Fails only as sink does. */
		[[nodiscard]] auto deflate_into(ca::span<const ca::byte> input, ca::compress::wrapper wrapper, ca::span<ca::byte> scratch, ca::impl::byte_sink sink) noexcept -> ca::result<ca::usz>;

	} // namespace impl

} // namespace ca

#endif // ca_collections_compress_impl_deflate_into_hpp
