#ifndef ca_collections_http_status_of_hpp
#define ca_collections_http_status_of_hpp

#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/error.hpp"
#include "5-collections/http/impl/status_codes.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- STATUS OF ------------------------------------------------------

		/* @DOC The status an error answers a request with: its own when it comes from
		   ca::http::refuse or an engine, 500 for any other. */
		[[nodiscard]] constexpr auto status_of(const ca::error error) noexcept -> ca::u32 {

			const int status = error.code() - ca::http::impl::STATUS_BASE;
			return status >= 400 && status <= 599 ? static_cast<ca::u32>(status) : 500U;
		}

	} // namespace http

} // namespace ca

#endif // ca_collections_http_status_of_hpp
