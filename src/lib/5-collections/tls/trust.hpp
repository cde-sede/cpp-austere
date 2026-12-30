#ifndef ca_collections_tls_trust_hpp
#define ca_collections_tls_trust_hpp

#include "5-collections/tls/crypto.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- TRUST ----------------------------------------------------------

		/* @DOC What a client judges servers by, borrowed from the ca::tls::roots that made it: the
		   trusted certificates, and the cryptography. The default one holds nothing: no TLS. */
		class trust final {


			private:

				// -- private types ------------------------------------------

				using self = ca::tls::trust;


				// -- private members ----------------------------------------

				ca::tls::crypto _crypto;
				void* _roots;


			public:

				// -- public lifecycle ---------------------------------------

				constexpr trust(void) noexcept
				: _crypto{}, _roots{nullptr} {
				}

				/* @DOC roots is what crypto's new_roots gave. */
				constexpr trust(const ca::tls::crypto& crypto, void* const roots) noexcept
				: _crypto{crypto}, _roots{roots} {
				}


				// -- accessors ----------------------------------------------

				/* @DOC Whether it is one. */
				[[nodiscard]] constexpr auto holds(void) const noexcept -> bool {
					return _crypto.holds();
				}

				[[nodiscard]] constexpr auto crypto(void) const noexcept -> const ca::tls::crypto& {
					return _crypto;
				}

				[[nodiscard]] constexpr auto roots(void) const noexcept -> void* {
					return _roots;
				}

		}; // class trust

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_trust_hpp
