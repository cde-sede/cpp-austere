#ifndef ca_collections_encode_hex_decode_hpp
#define ca_collections_encode_hex_decode_hpp

#include "1-primitives/integers/byte.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/encode/impl/hex_into.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HEX DECODE ---------------------------------------------------------

	/* @DOC The bytes text stands for in hexadecimal, in a new array: Python's bytes.fromhex,
	   without its spaces. Digits of either case, two a byte; an odd count or any other
	   character is errc::invalid_argument. In memory from ca::heap, or from the allocator
	   given first. */
	template <ca::is_allocator A>
	[[nodiscard]] auto hex_decode(const A& allocator, const ca::sv::str text) noexcept -> ca::result<ca::dynamic_array<ca::byte, A>> {

		ca::dynamic_array<ca::byte, A> out{allocator};
		const auto sized = out.resize(text.size() / 2U);
		if (!sized) [[unlikely]]
			return sized.propagate();
		const auto made = ca::impl::hex_from(text, out.data());
		if (!made) [[unlikely]] {
			static_cast<void>(out.cleanup());
			return made.propagate();
		}
		return out;
	}

	[[nodiscard]] inline auto hex_decode(const ca::sv::str text) noexcept -> ca::result<ca::dynamic_array<ca::byte>> {
		return ca::hex_decode(ca::heap{}, text);
	}

} // namespace ca

#endif // ca_collections_encode_hex_decode_hpp
