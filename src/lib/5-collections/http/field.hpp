#ifndef ca_collections_http_field_hpp
#define ca_collections_http_field_hpp

#include "2-vocabulary/sv/str.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- FIELD ----------------------------------------------------------

		/* @DOC A header field, borrowed: `{"content-type", "text/plain"}`. Names of received fields
		   are lowercase. */
		class field final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::field;


				// -- private members ----------------------------------------

				ca::sv::str _name;
				ca::sv::str _value;


			public:

				// -- public lifecycle ---------------------------------------

				constexpr field(void) noexcept
				: _name{}, _value{} {
				}

				constexpr field(const ca::sv::str name, const ca::sv::str value) noexcept
				: _name{name}, _value{value} {
				}


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto name(void) const noexcept -> ca::sv::str {
					return _name;
				}

				[[nodiscard]] constexpr auto value(void) const noexcept -> ca::sv::str {
					return _value;
				}

		}; // class field

	} // namespace http

} // namespace ca

#endif // ca_collections_http_field_hpp
