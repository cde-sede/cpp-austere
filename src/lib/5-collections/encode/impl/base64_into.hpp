#ifndef ca_collections_encode_impl_base64_into_hpp
#define ca_collections_encode_impl_base64_into_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/encode/base64_alphabet.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- BASE64 INTO --------------------------------------------------------

	namespace impl {

		/* @DOC How many characters size bytes make in alphabet. */
		[[nodiscard]] constexpr auto base64_size(const ca::usz size, const ca::base64_alphabet alphabet) noexcept -> ca::usz {
			return alphabet == ca::base64_alphabet::standard ? (size / 3U + (size % 3U != 0U ? 1U : 0U)) * 4U : size / 3U * 4U + (size % 3U * 4U + 2U) / 3U;
		}

		/* @DOC The most bytes size characters can stand for. */
		[[nodiscard]] constexpr auto base64_room(const ca::usz size) noexcept -> ca::usz {
			return size / 4U * 3U + 2U;
		}

		/* @DOC Writes data in base64 at out, which has room for base64_size characters. */
		auto base64_into(ca::span<const ca::byte> data, ca::base64_alphabet alphabet, char* out) noexcept -> void;

		/* @DOC Decodes text at out, which has base64_room bytes; returns how many it made.
		   errc::invalid_argument, the trace saying why, for text that base64_into never
		   writes, apart from the padding, which may be there or not in either alphabet. */
		[[nodiscard]] auto base64_from(ca::sv::str text, ca::base64_alphabet alphabet, ca::byte* out) noexcept -> ca::result<ca::usz>;

	} // namespace impl

} // namespace ca

#endif // ca_collections_encode_impl_base64_into_hpp
