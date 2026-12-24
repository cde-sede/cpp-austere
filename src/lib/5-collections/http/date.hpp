#ifndef ca_collections_http_date_hpp
#define ca_collections_http_date_hpp

#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/sv/str.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- DATE -----------------------------------------------------------

		/* @DOC A time as HTTP writes it, in UTC: "Sun, 06 Nov 1994 08:49:37 GMT". */
		class date final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::date;


				// -- private constants --------------------------------------

				static constexpr ca::usz SIZE = 29U;


				// -- private members ----------------------------------------

				char _text[SIZE];


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC The epoch. */
				date(void) noexcept
				: self{0} {
				}

				/* @DOC seconds since the epoch; the epoch itself for years outside 0 to 9999. */
				explicit date(ca::i64 seconds) noexcept;


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto view(void) const noexcept -> ca::sv::str {
					return ca::sv::str{_text, SIZE};
				}

		}; // class date

	} // namespace http

} // namespace ca

#endif // ca_collections_http_date_hpp
