#ifndef ca_collections_tls_impl_pem_hpp
#define ca_collections_tls_impl_pem_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- PEM ----------------------------------------------------------------

	/* @DOC One block of a PEM text: what follows BEGIN, and the base64 up to END. */
	struct pem_block final {
			using self = ca::tls::impl::pem_block;

			ca::sv::str _label;
			ca::sv::str _base64;
	}; // struct pem_block

	/* @DOC The next block of text, which then starts after it; nothing when there is none. */
	[[nodiscard]] auto next_pem(ca::sv::str& text) noexcept -> ca::optional<ca::tls::impl::pem_block>;

	/* @DOC Decodes base64, line breaks skipped, into out, which has room for 3 bytes of every 4
	   characters; returns the size. errc::invalid_argument for anything else. */
	[[nodiscard]] auto decode_base64(ca::sv::str base64, ca::span<ca::byte> out) noexcept -> ca::result<ca::usz>;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_pem_hpp
