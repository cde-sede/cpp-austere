#ifndef ca_collections_http_impl_reason_of_hpp
#define ca_collections_http_impl_reason_of_hpp

#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/sv/str.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- REASON OF ----------------------------------------------------------

	/* @DOC The reason phrase HTTP/1 puts after status, empty for one without a registered name. */
	[[nodiscard]] auto reason_of(ca::u32 status) noexcept -> ca::sv::str;

} // namespace ca::http::impl

#endif // ca_collections_http_impl_reason_of_hpp
