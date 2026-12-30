#ifndef ca_collections_tls_impl_transcript_hpp
#define ca_collections_tls_impl_transcript_hpp

#include "1-primitives/integers/byte.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/tls/crypto.hpp"
#include "5-collections/tls/crypto_state.hpp"
#include "5-collections/tls/impl/secret.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- TRANSCRIPT ---------------------------------------------------------

	/* @DOC The hash of the messages of a handshake, both sides', in order. */
	class transcript final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::transcript;


			// -- private members --------------------------------------------

			ca::tls::sha256_state _state;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Not begun. */
			transcript(void) noexcept
			: _state{} {
			}


			// -- methods ----------------------------------------------------

			/* @DOC No message yet. */
			auto begin(const ca::tls::crypto& crypto) noexcept -> void;

			/* @DOC One more message, whole, its header included. */
			auto add(const ca::tls::crypto& crypto, ca::span<const ca::byte> message) noexcept -> void;

			/* @DOC Puts the hash of the messages so far, a first ClientHello, in their place: before a
			   ServerHello that asks for another (RFC 8446 4.4.1). */
			auto restart(const ca::tls::crypto& crypto) noexcept -> void;

			/* @DOC The hash of the messages so far. */
			[[nodiscard]] auto hash(const ca::tls::crypto& crypto) const noexcept -> ca::tls::impl::secret;

			/* @DOC What a Finished says now from the side whose handshake secret is given. */
			[[nodiscard]] auto finished_mac(const ca::tls::crypto& crypto, const ca::tls::impl::secret& secret) const noexcept -> ca::tls::impl::secret;

			/* @DOC Forgets it. */
			auto wipe(void) noexcept -> void;

	}; // class transcript

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_transcript_hpp
