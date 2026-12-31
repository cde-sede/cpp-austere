#ifndef ca_collections_encode_hex_encode_hpp
#define ca_collections_encode_hex_encode_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/encode/impl/hex_into.hpp"
#include "5-collections/string/basic_str.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HEX ENCODE ---------------------------------------------------------

	/* @DOC data in hexadecimal, two digits a byte, 0-9 and a-f, as a new string: Python's
	   bytes.hex. In memory from ca::heap, or from the allocator given first; fails only as it
	   does. */
	template <ca::is_allocator A>
	[[nodiscard]] auto hex_encode(const A& allocator, const ca::span<const ca::byte> data) noexcept -> ca::result<ca::basic_str<char, A>> {

		ca::basic_str<char, A> out{allocator};
		const ca::usz size = data.size() * 2U;
		const auto reserved = out.reserve(size);
		if (!reserved) [[unlikely]]
			return reserved.propagate();
		ca::impl::hex_into(data, out.data());
		out.set_size(size);
		return out;
	}

	[[nodiscard]] inline auto hex_encode(const ca::span<const ca::byte> data) noexcept -> ca::result<ca::basic_str<char>> {
		return ca::hex_encode(ca::heap{}, data);
	}

} // namespace ca

#endif // ca_collections_encode_hex_encode_hpp
