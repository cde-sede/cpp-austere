#ifndef ca_collections_tls_impl_alert_codes_hpp
#define ca_collections_tls_impl_alert_codes_hpp

#include "2-vocabulary/error.hpp"
#include "5-collections/tls/alert.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- ALERT CODES --------------------------------------------------------

	/* @DOC TLS alerts as ca::error codes, past the HTTP statuses: ALERT_BASE + alert. */
	inline constexpr int ALERT_BASE = 11000;

	/* @DOC The error of alert. */
	[[nodiscard]] constexpr auto alert_error(const ca::tls::alert alert) noexcept -> ca::error {
		return ca::error{ca::tls::impl::ALERT_BASE + static_cast<int>(alert)};
	}

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_alert_codes_hpp
