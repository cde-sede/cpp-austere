#ifndef ca_collections_tls_alert_hpp
#define ca_collections_tls_alert_hpp

#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TLS ----------------------------------------------------------------

	namespace tls {


		// -- ALERT ----------------------------------------------------------

		/* @DOC Why a TLS connection ended, as told to the other side (RFC 8446 6). */
		enum class alert : ca::u8 {
			close_notify            = 0U,
			unexpected_message      = 10U,
			bad_record_mac          = 20U,
			record_overflow         = 22U,
			handshake_failure       = 40U,
			illegal_parameter       = 47U,
			decode_error            = 50U,
			decrypt_error           = 51U,
			protocol_version        = 70U,
			internal_error          = 80U,
			user_canceled           = 90U,
			missing_extension       = 109U,
			no_application_protocol = 120U,
		};

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_alert_hpp
