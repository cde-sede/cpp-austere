#ifndef ca_collections_tls_impl_client_hello_hpp
#define ca_collections_tls_impl_client_hello_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- CLIENT HELLO -------------------------------------------------------

	/* @DOC What a ClientHello offers, as views of it: lists are without their size, and empty when
	   absent. */
	struct client_hello final {
			using self = ca::tls::impl::client_hello;

			ca::span<const ca::byte> _session{};
			ca::span<const ca::byte> _ciphers{};
			ca::span<const ca::byte> _groups{};
			ca::span<const ca::byte> _shares{};
			ca::span<const ca::byte> _schemes{};
			ca::span<const ca::byte> _protocols{};
			bool _has_shares{false};
			bool _early_data{false};
	}; // struct client_hello

	/* @DOC Reads the body of a ClientHello. Fails with an alert: for one that is malformed, repeats an
	   extension, does not offer TLS 1.3 or lacks what it takes. */
	[[nodiscard]] auto read_client_hello(ca::span<const ca::byte> body) noexcept -> ca::result<ca::tls::impl::client_hello>;

	/* @DOC Whether value is among the 16-bit numbers of list. */
	[[nodiscard]] auto lists(ca::span<const ca::byte> list, ca::u32 value) noexcept -> bool;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_client_hello_hpp
