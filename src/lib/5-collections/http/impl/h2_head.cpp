#include "1-primitives/memory/copy_bytes.hpp"
#include "5-collections/http/impl/h2_head.hpp"
#include "5-collections/http/impl/has_control.hpp"
#include "5-collections/http/impl/head_rules.hpp"
#include "5-collections/http/impl/same_name.hpp"
#include "5-collections/http/impl/token_bytes.hpp"


namespace {

	/* Whether field is one HTTP/2 lets pass: a name in lowercase, a value without control characters
	   nor blanks around it, and nothing that concerns an HTTP/1 connection. */
	[[nodiscard]] auto is_clean(const ca::http::field& field) noexcept -> bool {

		const ca::sv::str name = field.name();
		const ca::sv::str value = field.value();
		for (const char c : name)
			if (ca::http::impl::TOKEN_BYTES[c] != c || c == '\0')
				return false;
		if (name.empty() || ca::http::impl::has_control(value) || ca::http::impl::without_blanks(value).size() != value.size())
			return false;
		if (name == "te")
			return ca::http::impl::same_name(value, "trailers");
		return name != "connection" && name != "transfer-encoding" && name != "keep-alive" && name != "upgrade" && name != "proxy-connection";
	}

	/* Whether a request shows field among its own. */
	[[nodiscard]] auto is_listed(const ca::http::field& field) noexcept -> bool {
		return field.name()[0U] != ':' && field.name() != "host" && field.name() != "expect";
	}

	/* Takes a pseudo-field: false for one that is unknown, repeated or empty. */
	[[nodiscard]] auto take_pseudo(const ca::http::field& field, ca::sv::str& scheme, ca::http::impl::h2_head& head) noexcept -> bool {

		const ca::sv::str name = field.name();
		ca::sv::str* const target = name == ":method" ? &head._method
			: name == ":path" ? &head._target
			: name == ":authority" ? &head._authority
			: name == ":scheme" ? &scheme
			: nullptr;
		if (target == nullptr || !target->empty() || field.value().empty())
			return false;
		*target = field.value();
		return true;
	}

} // namespace


[[nodiscard]] auto ca::http::impl::read_h2_head(const ca::borrowed_slice<const ca::http::field> list, ca::http::impl::h2_head& head) noexcept -> ca::u32 {

	ca::sv::str scheme{};
	ca::sv::str host{};
	bool pseudo = true;
	bool continues = true;
	for (const ca::http::field& f : list) {
		if (!f.name().empty() && f.name()[0U] == ':') {
			if (!pseudo || !take_pseudo(f, scheme, head))
				return ca::http::impl::MALFORMED;
			continue;
		}
		pseudo = false;
		if (!is_clean(f))
			return ca::http::impl::MALFORMED;
		if (f.name() == "host") {
			if (!host.empty() || f.value().empty())
				return ca::http::impl::MALFORMED;
			host = f.value();
		}
		else if (f.name() == "expect") {
			    continues = ca::http::impl::same_name(f.value(), "100-continue");
			head._expects = true;
		}
		else if (f.name() == "content-length") {
			ca::u64 length = 0U;
			if (head._length.has_value() || !ca::http::impl::parse_length(f.value(), length))
				return ca::http::impl::MALFORMED;
			head._length = length;
		}
		if (!is_listed(f))
			continue;
		if (f.name() == "cookie" && head._cookies++ != 0U) {
			head._bytes += 2U + f.value().size();
			continue;
		}
		++head._listed;
		head._bytes += f.name().size() + f.value().size();
	}

	if (!ca::http::impl::is_token(head._method))
		return ca::http::impl::MALFORMED;
	if (head._method == "CONNECT")
		return 501U;
	if (scheme.empty() || head._target.empty() || (!host.empty() && !head._authority.empty() && host != head._authority))
		return ca::http::impl::MALFORMED;
	if (head._authority.empty())
		head._authority = host;
	for (const char c : head._target)
		if (c <= ' ' || c == '\x7F' || c == '#')
			return ca::http::impl::MALFORMED;
	if (head._target[0U] != '/' && !(head._target == "*" && head._method == "OPTIONS"))
		return ca::http::impl::MALFORMED;
	if (head._authority.empty() || !ca::http::impl::is_authority(head._authority))
		return ca::http::impl::MALFORMED;
	return continues ? 0U : 417U;
}

[[nodiscard]] auto ca::http::impl::are_trailers(const ca::borrowed_slice<const ca::http::field> list) noexcept -> bool {

	for (const ca::http::field& f : list)
		if (!is_clean(f))
			return false;
	return true;
}

[[nodiscard]] auto ca::http::impl::copy_text(const ca::sv::str text, char*& at) noexcept -> ca::sv::str {

	const ca::sv::str copy{at, text.size()};
	ca::copy_bytes(at, text.data(), text.size());
	at += text.size();
	return copy;
}

[[nodiscard]] auto ca::http::impl::copy_fields(const ca::borrowed_slice<const ca::http::field> list, const ca::http::impl::h2_head& head, ca::http::field* fields, char* text) noexcept -> char* {

	bool joined = false;
	for (const ca::http::field& f : list) {
		if (!is_listed(f))
			continue;
		const ca::sv::str name = ca::http::impl::copy_text(f.name() == "cookie" && joined ? ca::sv::str{} : f.name(), text);
		if (f.name() != "cookie" || head._cookies == 1U) {
			*fields++ = ca::http::field{name, ca::http::impl::copy_text(f.value(), text)};
			continue;
		}
		if (joined)
			continue;
		joined = true;
		const char* const start = text;
		for (const ca::http::field& other : list) {
			if (other.name() != "cookie")
				continue;
			if (text != start)
				(void)ca::http::impl::copy_text("; ", text);
			(void)ca::http::impl::copy_text(other.value(), text);
		}
		*fields++ = ca::http::field{name, ca::sv::str{start, static_cast<ca::usz>(text - start)}};
	}
	return text;
}
