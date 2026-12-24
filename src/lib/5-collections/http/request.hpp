#ifndef ca_collections_http_request_hpp
#define ca_collections_http_request_hpp

#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/fields.hpp"
#include "5-collections/http/version.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- REQUEST --------------------------------------------------------

		namespace impl {
			class h1_core;
			class h2_core;
		} // namespace impl


		/* @DOC The head of a request, borrowed from the engine that parsed it: every view lasts until
		   the exchange ends. The same whatever the protocol: the host is authority(), never a
		   `host` field, and the fields that only concern the connection (connection,
		   transfer-encoding, keep-alive, upgrade, expect) are not among fields(). */
		class request final {


			private:

				// -- friends ------------------------------------------------

				friend class ca::http::impl::h1_core;
				friend class ca::http::impl::h2_core;


				// -- private types ------------------------------------------

				using self = ca::http::request;


				// -- private members ----------------------------------------

				ca::sv::str _method;
				ca::sv::str _path;
				ca::sv::str _query;
				ca::sv::str _authority;
				ca::http::fields _fields;
				ca::optional<ca::u64> _content_length;
				ca::http::version _version;


			public:

				// -- public lifecycle ---------------------------------------

				request(void) noexcept
				: _method{}, _path{}, _query{}, _authority{}, _fields{}, _content_length{ca::nullopt}, _version{ca::http::version::http_1_1} {
				}


				// -- accessors ----------------------------------------------

				/* @DOC The method, case kept: "GET". */
				[[nodiscard]] constexpr auto method(void) const noexcept -> ca::sv::str {
					return _method;
				}

				/* @DOC The target up to '?', percent-encoding kept: "/index.html"; "*" for OPTIONS *. */
				[[nodiscard]] constexpr auto path(void) const noexcept -> ca::sv::str {
					return _path;
				}

				/* @DOC What follows '?' in the target, percent-encoding kept; empty without one. */
				[[nodiscard]] constexpr auto query(void) const noexcept -> ca::sv::str {
					return _query;
				}

				/* @DOC The host the request is for, with its port when it has one: "example.org:8080".
				   Empty when an HTTP/1.0 peer sent none. */
				[[nodiscard]] constexpr auto authority(void) const noexcept -> ca::sv::str {
					return _authority;
				}

				[[nodiscard]] constexpr auto fields(void) const noexcept -> const ca::http::fields& {
					return _fields;
				}

				/* @DOC The body's size when the peer announced it. */
				[[nodiscard]] auto content_length(void) const noexcept -> ca::optional<ca::u64> {
					return _content_length;
				}

				[[nodiscard]] constexpr auto version(void) const noexcept -> ca::http::version {
					return _version;
				}

		}; // class request

	} // namespace http

} // namespace ca

#endif // ca_collections_http_request_hpp
