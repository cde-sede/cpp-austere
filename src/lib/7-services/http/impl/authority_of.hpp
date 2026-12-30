#ifndef ca_services_http_impl_authority_of_hpp
#define ca_services_http_impl_authority_of_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/net/ipv4_endpoint.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- AUTHORITY OF -------------------------------------------------------

	/* @DOC The size of the longest endpoint as text. */
	inline constexpr ca::usz ENDPOINT_TEXT = 24U;

	/* @DOC endpoint as an authority, over to, without the port the scheme implies: 443 when secure,
	   80 otherwise. */
	[[nodiscard]] auto authority_of(ca::sys::ipv4_endpoint endpoint, bool secure, char (&to)[ca::http::impl::ENDPOINT_TEXT]) noexcept -> ca::sv::str;

	/* @DOC The host of an authority: without its port, nor the brackets of an IPv6 address. Empty for
	   one that has none. */
	[[nodiscard]] auto host_of(ca::sv::str authority) noexcept -> ca::sv::str;

} // namespace ca::http::impl

#endif // ca_services_http_impl_authority_of_hpp
