#ifndef ca_collections_http_event_hpp
#define ca_collections_http_event_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/http/event_kind.hpp"
#include "5-collections/http/request.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- EVENT ----------------------------------------------------------

		/* @DOC One step of an exchange, from an engine. stream() names the exchange, and is what the
		   engine's respond, send, finish and consume take. */
		class event final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::event;


				// -- private members ----------------------------------------

				const ca::http::request* _request;
				ca::span<const ca::byte> _body;
				ca::u64 _stream;
				ca::http::event_kind _kind;


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC Made by engines; body is empty unless kind is event_kind::body. */
				constexpr event(const ca::http::event_kind kind, const ca::u64 stream, const ca::http::request& request, const ca::span<const ca::byte> body) noexcept
				: _request{&request}, _body{body}, _stream{stream}, _kind{kind} {
				}


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto kind(void) const noexcept -> ca::http::event_kind {
					return _kind;
				}

				[[nodiscard]] constexpr auto stream(void) const noexcept -> ca::u64 {
					return _stream;
				}

				/* @DOC The request the event belongs to, whatever its kind. */
				[[nodiscard]] constexpr auto request(void) const noexcept -> const ca::http::request& {
					return *_request;
				}

				/* @DOC The bytes received, valid until consumed. */
				[[nodiscard]] constexpr auto body(void) const noexcept -> ca::span<const ca::byte> {
					return _body;
				}

		}; // class event

	} // namespace http

} // namespace ca

#endif // ca_collections_http_event_hpp
