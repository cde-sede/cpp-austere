#ifndef ca_collections_http_response_hpp
#define ca_collections_http_response_hpp

#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "5-collections/http/fields.hpp"
#include "5-collections/http/version.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- RESPONSE -------------------------------------------------------

		namespace impl {
			class h1_client_core;
		} // namespace impl


		/* @DOC The head of a response, borrowed from the engine that parsed it: every view lasts until
		   the exchange ends. The same whatever the protocol: the fields that only concern the
		   connection (connection, transfer-encoding, keep-alive, upgrade) are not among fields(). */
		class response final {


			private:

				// -- friends ------------------------------------------------

				friend class ca::http::impl::h1_client_core;


				// -- private types ------------------------------------------

				using self = ca::http::response;


				// -- private members ----------------------------------------

				ca::http::fields _fields;
				ca::optional<ca::u64> _content_length;
				ca::u32 _status;
				ca::http::version _version;


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC No response yet: status 0, no field. */
				constexpr response(void) noexcept
				: _fields{}, _content_length{ca::nullopt}, _status{0U}, _version{ca::http::version::http_1_1} {
				}


				// -- accessors ----------------------------------------------

				/* @DOC The status, 200 to 999: informational ones (1xx) are never given. */
				[[nodiscard]] constexpr auto status(void) const noexcept -> ca::u32 {
					return _status;
				}

				[[nodiscard]] constexpr auto fields(void) const noexcept -> const ca::http::fields& {
					return _fields;
				}

				/* @DOC The size the peer announced. For the answer to a HEAD and for a 304, which have no
				   body, the size it would have. */
				[[nodiscard]] auto content_length(void) const noexcept -> ca::optional<ca::u64> {
					return _content_length;
				}

				[[nodiscard]] constexpr auto version(void) const noexcept -> ca::http::version {
					return _version;
				}

		}; // class response

	} // namespace http

} // namespace ca

#endif // ca_collections_http_response_hpp
