#ifndef ca_collections_http_impl_same_name_hpp
#define ca_collections_http_impl_same_name_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/impl/token_bytes.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- SAME NAME ----------------------------------------------------------

	/* @DOC Whether text is lower, a lowercase token, in any case. */
	[[nodiscard]] constexpr auto same_name(const ca::sv::str text, const ca::sv::str lower) noexcept -> bool {

		if (text.size() != lower.size())
			return false;
		const char* const a = text.data();
		const char* const b = lower.data();
		for (ca::usz i = 0U; i < text.size(); ++i)
			if (ca::http::impl::TOKEN_BYTES[a[i]] != b[i])
				return false;
		return true;
	}

} // namespace ca::http::impl

#endif // ca_collections_http_impl_same_name_hpp
