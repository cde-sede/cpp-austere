#ifndef ca_collections_http_refuse_hpp
#define ca_collections_http_refuse_hpp

#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/failure.hpp"
#include "5-collections/http/impl/status_codes.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- REFUSE ---------------------------------------------------------

		/* @DOC The failure a handler returns to answer with an error status, 400 to 599 (500 for
		   anything else): `return ca::http::refuse(404U);`. status_of reads it back. */
		[[nodiscard]] constexpr auto refuse(const ca::u32 status) noexcept -> ca::failure<ca::error> {

			const ca::u32 sent = status >= 400U && status <= 599U ? status : 500U;
			return ca::failure<ca::error>{ca::error{ca::http::impl::STATUS_BASE + static_cast<int>(sent)}};
		}

	} // namespace http

} // namespace ca

#endif // ca_collections_http_refuse_hpp
