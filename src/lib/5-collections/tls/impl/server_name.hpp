#ifndef ca_collections_tls_impl_server_name_hpp
#define ca_collections_tls_impl_server_name_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/sv/str.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- SERVER NAME --------------------------------------------------------

	/* @DOC The size of the longest host name. */
	inline constexpr ca::usz MAX_NAME = 253U;

	/* @DOC Whether name can be a server's: a host name in ASCII without a dot at its end, or an IP
	   address without brackets. */
	[[nodiscard]] auto is_server_name(ca::sv::str name) noexcept -> bool;

	/* @DOC Whether a server's name is an IP address, which is never sent as a name (RFC 6066 3): no
	   top-level domain is made of digits, and no host name has a colon. */
	[[nodiscard]] auto is_address(ca::sv::str name) noexcept -> bool;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_server_name_hpp
