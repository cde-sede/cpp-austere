#ifndef ca_collections_encode_base64_encode_hpp
#define ca_collections_encode_base64_encode_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/encode/base64_alphabet.hpp"
#include "5-collections/encode/impl/base64_into.hpp"
#include "5-collections/string/basic_str.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- BASE64 ENCODE ------------------------------------------------------

	/* @DOC data in base64 (RFC 4648), four characters for three bytes, as a new string: Python's
	   base64.b64encode, or urlsafe_b64encode without its padding for base64_alphabet::url. No
	   line breaks. In memory from ca::heap, or from the allocator given first; fails only as
	   it does. */
	template <ca::is_allocator A>
	[[nodiscard]] auto base64_encode(const A& allocator, const ca::span<const ca::byte> data, const ca::base64_alphabet alphabet = ca::base64_alphabet::standard) noexcept -> ca::result<ca::basic_str<char, A>> {

		ca::basic_str<char, A> out{allocator};
		const ca::usz size = ca::impl::base64_size(data.size(), alphabet);
		const auto reserved = out.reserve(size);
		if (!reserved) [[unlikely]]
			return reserved.propagate();
		ca::impl::base64_into(data, alphabet, out.data());
		out.set_size(size);
		return out;
	}

	[[nodiscard]] inline auto base64_encode(const ca::span<const ca::byte> data, const ca::base64_alphabet alphabet = ca::base64_alphabet::standard) noexcept -> ca::result<ca::basic_str<char>> {
		return ca::base64_encode(ca::heap{}, data, alphabet);
	}

} // namespace ca

#endif // ca_collections_encode_base64_encode_hpp
