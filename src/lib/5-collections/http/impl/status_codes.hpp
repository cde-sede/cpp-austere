#ifndef ca_collections_http_impl_status_codes_hpp
#define ca_collections_http_impl_status_codes_hpp


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- STATUS CODES -------------------------------------------------------

	/* @DOC HTTP statuses as ca::error codes, past every errno: STATUS_BASE + status. */
	inline constexpr int STATUS_BASE = 10000;

} // namespace ca::http::impl

#endif // ca_collections_http_impl_status_codes_hpp
