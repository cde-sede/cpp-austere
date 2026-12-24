#ifndef ca_services_http_call_id_hpp
#define ca_services_http_call_id_hpp

#include "1-primitives/integers/u64.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- CALL ID --------------------------------------------------------

		/* @DOC Names a call of a client for as long as the client lives: never reused, so it can be
		   kept past the call's end, and by another thread, and looked up with client::find. The
		   default one names no call. */
		class call_id final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::call_id;


				// -- private members ----------------------------------------

				ca::u64 _serial;


			public:

				// -- public lifecycle ---------------------------------------

				constexpr call_id(void) noexcept
				: _serial{0U} {
				}

				/* @DOC Made by clients. */
				constexpr explicit call_id(const ca::u64 serial) noexcept
				: _serial{serial} {
				}


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto serial(void) const noexcept -> ca::u64 {
					return _serial;
				}


				// -- comparison ---------------------------------------------

				[[nodiscard]] friend constexpr auto operator==(const self& a, const self& b) noexcept -> bool {
					return a._serial == b._serial;
				}

		}; // class call_id

	} // namespace http

} // namespace ca

#endif // ca_services_http_call_id_hpp
