#ifndef ca_collections_tls_alert_of_hpp
#define ca_collections_tls_alert_of_hpp

#include "1-primitives/integers/u8.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "5-collections/tls/alert.hpp"
#include "5-collections/tls/impl/alert_codes.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- ALERT OF -------------------------------------------------------

		/* @DOC The alert in an error of a TLS engine, sent or received; nothing for another error. */
		[[nodiscard]] inline auto alert_of(const ca::error error) noexcept -> ca::optional<ca::tls::alert> {

			const int code = error.code() - ca::tls::impl::ALERT_BASE;
			if (code < 0 || code > 255)
				return ca::nullopt;
			return static_cast<ca::tls::alert>(static_cast<ca::u8>(code));
		}

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_alert_of_hpp
