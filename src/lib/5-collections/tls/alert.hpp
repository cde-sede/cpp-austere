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
			bad_certificate         = 42U,
			unsupported_certificate = 43U,
			certificate_revoked     = 44U,
			certificate_expired     = 45U,
			certificate_unknown     = 46U,
			illegal_parameter       = 47U,
			unknown_ca              = 48U,
			access_denied           = 49U,
			decode_error            = 50U,
			decrypt_error           = 51U,
			protocol_version        = 70U,
			insufficient_security   = 71U,
			internal_error          = 80U,
			user_canceled           = 90U,
			missing_extension       = 109U,
			unsupported_extension   = 110U,
			unrecognized_name       = 112U,
			certificate_required    = 116U,
			no_application_protocol = 120U,
		};

	} // namespace tls

} // namespace ca

#endif // ca_collections_tls_alert_hpp
