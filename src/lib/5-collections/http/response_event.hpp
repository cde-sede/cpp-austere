#ifndef ca_collections_http_response_event_hpp
#define ca_collections_http_response_event_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/http/response.hpp"
#include "5-collections/http/response_event_kind.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- RESPONSE EVENT -------------------------------------------------

		/* @DOC One step of an exchange as a client sees it: ca::http::event for the other side.
		   stream() names the exchange, as the engine's begin returned it. */
		class response_event final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::response_event;


				// -- private members ----------------------------------------

				const ca::http::response* _response;
				ca::span<const ca::byte> _body;
				ca::u64 _stream;
				ca::http::response_event_kind _kind;


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC Made by engines; body is empty unless kind is response_event_kind::body. */
				constexpr response_event(const ca::http::response_event_kind kind, const ca::u64 stream, const ca::http::response& response, const ca::span<const ca::byte> body) noexcept
				: _response{&response}, _body{body}, _stream{stream}, _kind{kind} {
				}


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto kind(void) const noexcept -> ca::http::response_event_kind {
					return _kind;
				}

				[[nodiscard]] constexpr auto stream(void) const noexcept -> ca::u64 {
					return _stream;
				}

				/* @DOC The response the event belongs to, whatever its kind. */
				[[nodiscard]] constexpr auto response(void) const noexcept -> const ca::http::response& {
					return *_response;
				}

				/* @DOC The bytes received, valid until consumed. */
				[[nodiscard]] constexpr auto body(void) const noexcept -> ca::span<const ca::byte> {
					return _body;
				}

		}; // class response_event

	} // namespace http

} // namespace ca

#endif // ca_collections_http_response_event_hpp
