#ifndef ca_collections_http_impl_static_table_hpp
#define ca_collections_http_impl_static_table_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/field.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- STATIC TABLE -------------------------------------------------------

	/* @DOC The size of HPACK's static table (RFC 7541, appendix A). */
	inline constexpr ca::usz STATIC_FIELDS = 61U;

	/* @DOC Its entry index, 1 to STATIC_FIELDS. */
	[[nodiscard]] auto static_field(ca::usz index) noexcept -> const ca::http::field&;

	/* @DOC The first entry called name, in any case; 0 when there is none. */
	[[nodiscard]] auto static_name(ca::sv::str name) noexcept -> ca::usz;

} // namespace ca::http::impl

#endif // ca_collections_http_impl_static_table_hpp
