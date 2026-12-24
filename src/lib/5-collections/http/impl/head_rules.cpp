#include "1-primitives/integers/usz.hpp"
#include "1-primitives/limits.hpp"
#include "5-collections/http/impl/has_control.hpp"
#include "5-collections/http/impl/head_rules.hpp"
#include "5-collections/http/impl/same_name.hpp"
#include "5-collections/http/impl/token_bytes.hpp"


namespace {

	constexpr ca::u64 MAX_U64 = ca::limits<ca::u64>::max();

	[[nodiscard]] constexpr auto is_blank(const char c) noexcept -> bool {
		return c == ' ' || c == '\t';
	}

	/* Fields a response never carries: the engine writes the framing itself. */
	[[nodiscard]] auto is_framing_name(const ca::sv::str name) noexcept -> bool {
		return ca::http::impl::same_name(name, "connection") || ca::http::impl::same_name(name, "content-length") || ca::http::impl::same_name(name, "transfer-encoding")
			|| ca::http::impl::same_name(name, "keep-alive") || ca::http::impl::same_name(name, "proxy-connection") || ca::http::impl::same_name(name, "upgrade");
	}

} // namespace


[[nodiscard]] auto ca::http::impl::is_token(const ca::sv::str text) noexcept -> bool {

	for (const char c : text)
		if (ca::http::impl::TOKEN_BYTES[c] == '\0')
			return false;
	return !text.empty();
}

[[nodiscard]] auto ca::http::impl::without_blanks(ca::sv::str text) noexcept -> ca::sv::str {

	const char* first = text.begin();
	const char* last = text.end();
	while (first != last && is_blank(*first))
		++first;
	while (first != last && is_blank(last[-1]))
		--last;
	return ca::sv::str{first, static_cast<ca::usz>(last - first)};
}

[[nodiscard]] auto ca::http::impl::parse_length(const ca::sv::str text, ca::u64& length) noexcept -> bool {

	length = 0U;
	for (const char c : text) {
		if (c < '0' || c > '9')
			return false;
		const ca::u64 digit = static_cast<ca::u64>(c - '0');
		if (length > (MAX_U64 - digit) / 10U)
			return false;
		length = length * 10U + digit;
	}
	return !text.empty();
}

[[nodiscard]] auto ca::http::impl::is_authority(const ca::sv::str text) noexcept -> bool {

	for (const char c : text)
		if (c <= ' ' || c == '\x7F' || c == '/' || c == '?' || c == '#' || c == '@' || c == '\\' || c == ',')
			return false;
	return true;
}

[[nodiscard]] auto ca::http::impl::is_response_field(const ca::http::field& field) noexcept -> bool {
	return ca::http::impl::is_token(field.name()) && !ca::http::impl::has_control(field.value()) && !is_framing_name(field.name());
}

[[nodiscard]] auto ca::http::impl::is_request_field(const ca::http::field& field) noexcept -> bool {
	return ca::http::impl::is_response_field(field) && !ca::http::impl::same_name(field.name(), "host") && !ca::http::impl::same_name(field.name(), "expect") && !ca::http::impl::same_name(field.name(), "te");
}

[[nodiscard]] auto ca::http::impl::lists_among(const ca::sv::str list, const ca::sv::str lower) noexcept -> bool {

	for (const ca::sv::str item : list.split(","))
		if (ca::http::impl::same_name(ca::http::impl::without_blanks(item), lower))
			return true;
	return false;
}
