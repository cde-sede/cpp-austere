#ifndef ca_collections_http_impl_head_rules_hpp
#define ca_collections_http_impl_head_rules_hpp

#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/same_name.hpp"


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

	/* @DOC Whether a request may be given field: what is_response_field says, and none of host, which
	   is the request's authority, expect and te, whose answers the engines do not wait for. */
	[[nodiscard]] auto is_request_field(const ca::http::field& field) noexcept -> bool;

	/* @DOC lists for a list of several. */
	[[nodiscard]] auto lists_among(ca::sv::str list, ca::sv::str lower) noexcept -> bool;

	/* @DOC Whether list, comma-separated tokens in any case without blanks around the whole, holds
	   lower. Inline for the usual list of one. */
	[[nodiscard]] inline auto lists(const ca::sv::str list, const ca::sv::str lower) noexcept -> bool {
		return ca::http::impl::same_name(list, lower) || (list.contains(',') && ca::http::impl::lists_among(list, lower));
	}

} // namespace ca::http::impl

#endif // ca_collections_http_impl_head_rules_hpp
