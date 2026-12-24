#ifndef ca_collections_http_impl_take_field_hpp
#define ca_collections_http_impl_take_field_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/find_byte.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/has_control.hpp"
#include "5-collections/http/impl/head_rules.hpp"
#include "5-collections/http/impl/token_bytes.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- TAKE FIELD ---------------------------------------------------------

	/* @DOC Reads the field line at at, whose CR LF a head_scanner found before end, and moves at past
	   it: field is its name, lowercased in place, and its value without the blanks around it. False
	   for a line that is no field: no name, no colon right after it, a control character. */
	[[nodiscard]] inline auto take_field(char*& at, const char* const end, ca::http::field& field) noexcept -> bool {

		char* const line = at;
		const ca::usz left = static_cast<ca::usz>(end - line);
		const ca::usz size = static_cast<ca::usz>(ca::find_byte(line, '\n', left) - line) - 1U;
		ca::usz name_size = 0U;
		for (; name_size < size; ++name_size) {
			const char c = ca::http::impl::TOKEN_BYTES[line[name_size]];
			if (c == '\0')
				break;
			line[name_size] = c;
		}
		if (name_size == 0U || name_size == size || line[name_size] != ':')
			return false;
		const ca::sv::str value = ca::http::impl::without_blanks(ca::sv::str{line + name_size + 1U, size - name_size - 1U});
		if (ca::http::impl::has_control(value))
			return false;
		field = ca::http::field{ca::sv::str{line, name_size}, value};
		   at = line + size + 2U;
		return true;
	}

} // namespace ca::http::impl

#endif // ca_collections_http_impl_take_field_hpp
