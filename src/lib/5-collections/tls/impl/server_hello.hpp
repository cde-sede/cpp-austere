#ifndef ca_collections_tls_impl_server_hello_hpp
#define ca_collections_tls_impl_server_hello_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- SERVER HELLO -------------------------------------------------------

	/* @DOC What a ServerHello says, as views of it. One that asks for another hello has a group or a
	   cookie or both, and no share; another has a group, 0 when absent, and a share. */
	struct server_hello final {
			using self = ca::tls::impl::server_hello;

			ca::span<const ca::byte> _session{};
			ca::span<const ca::byte> _share{};
			ca::span<const ca::byte> _cookie{};
			ca::u32 _cipher{0U};
			ca::u32 _group{0U};
			bool _is_retry{false};
	}; // struct server_hello

	/* @DOC Reads the body of a ServerHello. Fails with an alert: for one that is malformed, repeats an
	   extension or has one nobody asked for, or is not TLS 1.3's (alert::protocol_version). */
	[[nodiscard]] auto read_server_hello(ca::span<const ca::byte> body) noexcept -> ca::result<ca::tls::impl::server_hello>;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_server_hello_hpp
