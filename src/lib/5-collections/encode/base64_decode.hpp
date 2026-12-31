#ifndef ca_collections_encode_base64_decode_hpp
#define ca_collections_encode_base64_decode_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/encode/base64_alphabet.hpp"
#include "5-collections/encode/impl/base64_into.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- BASE64 DECODE ------------------------------------------------------

	/* @DOC The bytes text stands for in base64, in a new array: Python's base64.b64decode with
	   validate=True. Strict, so that one text stands for one sequence of bytes: only the
	   characters of the alphabet, no spaces or line breaks, no bits set past the last byte;
	   the padding may be there or not, in either alphabet, but not half of it. Anything else
	   is errc::invalid_argument, the trace saying what. In memory from ca::heap, or from the
	   allocator given first. */
	template <ca::is_allocator A>
	[[nodiscard]] auto base64_decode(const A& allocator, const ca::sv::str text, const ca::base64_alphabet alphabet = ca::base64_alphabet::standard) noexcept -> ca::result<ca::dynamic_array<ca::byte, A>> {

		ca::dynamic_array<ca::byte, A> out{allocator};
		const auto sized = out.resize(ca::impl::base64_room(text.size()));
		if (!sized) [[unlikely]]
			return sized.propagate();
		const auto made = ca::impl::base64_from(text, alphabet, out.data());
		if (!made) [[unlikely]] {
			static_cast<void>(out.cleanup());
			return made.propagate();
		}
		const auto trimmed = out.resize(*made);
		if (!trimmed) [[unlikely]] {
			static_cast<void>(out.cleanup());
			return trimmed.propagate();
		}
		return out;
	}

	[[nodiscard]] inline auto base64_decode(const ca::sv::str text, const ca::base64_alphabet alphabet = ca::base64_alphabet::standard) noexcept -> ca::result<ca::dynamic_array<ca::byte>> {
		return ca::base64_decode(ca::heap{}, text, alphabet);
	}

} // namespace ca

#endif // ca_collections_encode_base64_decode_hpp
