#ifndef ca_collections_compress_deflate_hpp
#define ca_collections_compress_deflate_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/compress/impl/byte_sink.hpp"
#include "5-collections/compress/impl/deflate_into.hpp"
#include "5-collections/compress/wrapper.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- COMPRESS -----------------------------------------------------------

	namespace compress {


		// -- DEFLATE --------------------------------------------------------

		/* @DOC data compressed, in a new array: DEFLATE in the wrapper said, gzip unless told
		   otherwise, which gunzip, zlib and every browser read, and which ca::compress::inflate
		   turns back into data. Repeats within the last 32 KiB become references, then each
		   block gets the shorter of its own Huffman codes, the fixed ones or no coding at all,
		   so data that does not compress grows by five bytes per 32 KiB and the wrapper. The
		   same input gives the same bytes on every machine: no time, no name in the gzip
		   header. In memory from ca::heap, or from the allocator given first, which also lends
		   320 KiB of working memory for the length of the call. Fails only as the allocator
		   does. */
		template <ca::is_allocator A>
		[[nodiscard]] auto deflate(const A& allocator, const ca::span<const ca::byte> data, const ca::compress::wrapper wrapper = ca::compress::wrapper::gzip) noexcept -> ca::result<ca::dynamic_array<ca::byte, A>> {

			const auto scratch = allocator.allocate(ca::impl::DEFLATE_SCRATCH, alignof(ca::u32));
			if (!scratch) [[unlikely]]
				return scratch.propagate();
			ca::dynamic_array<ca::byte, A> out{allocator};
			const auto size = ca::impl::deflate_into(data, wrapper, ca::span<ca::byte>{static_cast<ca::byte*>(scratch->data()), ca::impl::DEFLATE_SCRATCH}, ca::impl::byte_sink::of(out));
			allocator.deallocate(*scratch, alignof(ca::u32));
			if (!size) [[unlikely]] {
				static_cast<void>(out.cleanup());
				return size.propagate();
			}
			const auto trimmed = out.resize(*size);
			if (!trimmed) [[unlikely]] {
				static_cast<void>(out.cleanup());
				return trimmed.propagate();
			}
			return out;
		}

		[[nodiscard]] inline auto deflate(const ca::span<const ca::byte> data, const ca::compress::wrapper wrapper = ca::compress::wrapper::gzip) noexcept -> ca::result<ca::dynamic_array<ca::byte>> {
			return ca::compress::deflate(ca::heap{}, data, wrapper);
		}

	} // namespace compress

} // namespace ca

#endif // ca_collections_compress_deflate_hpp
