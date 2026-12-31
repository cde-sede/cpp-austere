#ifndef ca_collections_compress_inflate_hpp
#define ca_collections_compress_inflate_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/limits.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/compress/impl/byte_sink.hpp"
#include "5-collections/compress/impl/inflate_into.hpp"
#include "5-collections/compress/wrapper.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- COMPRESS -----------------------------------------------------------

	namespace compress {


		// -- INFLATE --------------------------------------------------------

		/* @DOC The data that data, compressed, stands for, in a new array: what gzip, zlib or any
		   other DEFLATE compressor made, in the wrapper said (gzip unless told otherwise; every
		   member of a gzip file). The whole input is given and checked: its framing, its
		   checksum, and that nothing follows it. limit bounds the result, which may be a
		   thousand times the input: give one for data from elsewhere. In memory from ca::heap,
		   or from the allocator given first. errc::protocol_error for data that is not what
		   wrapper says, is cut short or is corrupt; errc::no_space past limit;
		   errc::not_supported for zlib data that needs a preset dictionary; or the
		   allocator's failure. */
		template <ca::is_allocator A>
		[[nodiscard]] auto inflate(const A& allocator, const ca::span<const ca::byte> data, const ca::compress::wrapper wrapper = ca::compress::wrapper::gzip, const ca::usz limit = ca::limits<ca::usz>::max()) noexcept -> ca::result<ca::dynamic_array<ca::byte, A>> {

			ca::dynamic_array<ca::byte, A> out{allocator};
			const auto size = ca::impl::inflate_into(data, wrapper, limit, ca::impl::byte_sink::of(out));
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

		[[nodiscard]] inline auto inflate(const ca::span<const ca::byte> data, const ca::compress::wrapper wrapper = ca::compress::wrapper::gzip, const ca::usz limit = ca::limits<ca::usz>::max()) noexcept -> ca::result<ca::dynamic_array<ca::byte>> {
			return ca::compress::inflate(ca::heap{}, data, wrapper, limit);
		}

	} // namespace compress

} // namespace ca

#endif // ca_collections_compress_inflate_hpp
