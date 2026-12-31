#ifndef ca_collections_encode_impl_hex_into_hpp
#define ca_collections_encode_impl_hex_into_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HEX INTO -----------------------------------------------------------

	namespace impl {

		/* @DOC Writes each byte of data as two digits, 0-9 and a-f, at out, which has room for
		   twice as many characters. */
		auto hex_into(ca::span<const ca::byte> data, char* out) noexcept -> void;

		/* @DOC Decodes pairs of digits, of either case, at out, which has half as many bytes;
		   returns how many it made. errc::invalid_argument for an odd count or another
		   character. */
		[[nodiscard]] auto hex_from(ca::sv::str text, ca::byte* out) noexcept -> ca::result<ca::usz>;

	} // namespace impl

} // namespace ca

#endif // ca_collections_encode_impl_hex_into_hpp
