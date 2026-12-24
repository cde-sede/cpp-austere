#ifndef ca_services_http_exchange_id_hpp
#define ca_services_http_exchange_id_hpp

#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- EXCHANGE ID ----------------------------------------------------

		/* @DOC Names an exchange of a server for as long as the server lives: never reused, so it can
		   be kept past the exchange, or handed to another thread and back. server::find takes it. */
		class exchange_id final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::exchange_id;


				// -- private members ----------------------------------------

				ca::u64 _stream;
				ca::u32 _slot;
				ca::u32 _serial;


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC Names no exchange. */
				constexpr exchange_id(void) noexcept
				: _stream{0U}, _slot{0U}, _serial{0U} {
				}

				/* @DOC The exchange stream of the connection in slot, the serial-th to be there. */
				constexpr exchange_id(const ca::u32 slot, const ca::u32 serial, const ca::u64 stream) noexcept
				: _stream{stream}, _slot{slot}, _serial{serial} {
				}


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto stream(void) const noexcept -> ca::u64 {
					return _stream;
				}

				[[nodiscard]] constexpr auto slot(void) const noexcept -> ca::u32 {
					return _slot;
				}

				[[nodiscard]] constexpr auto serial(void) const noexcept -> ca::u32 {
					return _serial;
				}


				// -- comparison ---------------------------------------------

				[[nodiscard]] constexpr auto operator==(const self&) const noexcept -> bool = default;

		}; // class exchange_id

	} // namespace http

} // namespace ca

#endif // ca_services_http_exchange_id_hpp
