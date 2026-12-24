#ifndef ca_collections_http_impl_head_rules_hpp
#define ca_collections_http_impl_head_rules_hpp

#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/field.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- HEAD RULES ---------------------------------------------------------

	/* @DOC Whether text is a token: a method, a field name. */
	[[nodiscard]] auto is_token(ca::sv::str text) noexcept -> bool;

	/* @DOC text without the spaces and tabs around it. */
	[[nodiscard]] auto without_blanks(ca::sv::str text) noexcept -> ca::sv::str;

	/* @DOC Reads a Content-Length; false for anything but digits that fit. */
	[[nodiscard]] auto parse_length(ca::sv::str text, ca::u64& length) noexcept -> bool;

	/* @DOC Whether text can be the host a request is for. */
	[[nodiscard]] auto is_authority(ca::sv::str text) noexcept -> bool;

	/* @DOC Whether a response may be given field: a clean name and value, and no framing, which the
	   engines write themselves. */
	[[nodiscard]] auto is_response_field(const ca::http::field& field) noexcept -> bool;

} // namespace ca::http::impl

#endif // ca_collections_http_impl_head_rules_hpp
