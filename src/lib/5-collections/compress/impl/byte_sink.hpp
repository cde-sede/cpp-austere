#ifndef ca_collections_compress_impl_byte_sink_hpp
#define ca_collections_compress_impl_byte_sink_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/array/dynamic_array.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- BYTE SINK ----------------------------------------------------------

	namespace impl {

		/* @DOC Where inflate_into and deflate_into write: one block of bytes they ask to be longer
		   as they go, so their code is compiled once for every allocator. grow(context, size)
		   gives the block made size bytes long, what it held kept at the same offsets. */
		struct byte_sink final {

				using self      = ca::impl::byte_sink;
				using grow_type = auto (*)(void* context, ca::usz size) noexcept -> ca::result<ca::span<ca::byte>>;

				grow_type _grow;
				void* _context;

				/* @DOC The sink that resizes out, an array of bytes or of char; out outlives it. */
				template <typename C, ca::is_allocator A>
				requires (sizeof(C) == 1U)
				[[nodiscard]] static auto of(ca::dynamic_array<C, A>& out) noexcept -> self {
					return self{
						[](void* const context, const ca::usz size) noexcept -> ca::result<ca::span<ca::byte>> {
							ca::dynamic_array<C, A>& array = *static_cast<ca::dynamic_array<C, A>*>(context);
							const auto resized = array.resize(size);
							if (!resized) [[unlikely]]
								return resized.propagate();
							return ca::span<ca::byte>{reinterpret_cast<ca::byte*>(array.data()), array.size()};
						},
						&out};
				}

		}; // struct byte_sink

	} // namespace impl

} // namespace ca

#endif // ca_collections_compress_impl_byte_sink_hpp
