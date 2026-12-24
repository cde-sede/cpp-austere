#ifndef ca_collections_http_fields_hpp
#define ca_collections_http_fields_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/same_name.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- FIELDS ---------------------------------------------------------

		/* @DOC The header fields of a message, in the order received, borrowed. Lookups are linear
		   and compare names in any case. */
		class fields final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::fields;


				// -- private members ----------------------------------------

				ca::borrowed_slice<const ca::http::field> _list;


			public:

				// -- public lifecycle ---------------------------------------

				constexpr fields(void) noexcept
				: _list{} {
				}

				/* @DOC Over list, names lowercase. */
				constexpr explicit fields(const ca::borrowed_slice<const ca::http::field> list) noexcept
				: _list{list} {
				}


				// -- iterators ----------------------------------------------

				[[nodiscard]] constexpr auto begin(void) const noexcept -> const ca::http::field* {
					return _list.begin();
				}

				[[nodiscard]] constexpr auto end(void) const noexcept -> const ca::http::field* {
					return _list.end();
				}


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto size(void) const noexcept -> ca::usz {
					return _list.size();
				}

				[[nodiscard]] constexpr auto empty(void) const noexcept -> bool {
					return _list.empty();
				}


				// -- methods ------------------------------------------------

				/* @DOC The value of the first field called name, or nothing. */
				[[nodiscard]] constexpr auto get(const ca::sv::str name) const noexcept -> ca::optional<ca::sv::str> {

					for (const ca::http::field& f : _list)
						if (ca::http::impl::same_name(name, f.name()))
							return f.value();
					return ca::nullopt;
				}

				/* @DOC How many fields are called name. */
				[[nodiscard]] constexpr auto count(const ca::sv::str name) const noexcept -> ca::usz {

					ca::usz found = 0U;
					for (const ca::http::field& f : _list)
						found += ca::http::impl::same_name(name, f.name()) ? 1U : 0U;
					return found;
				}

		}; // class fields

	} // namespace http

} // namespace ca

#endif // ca_collections_http_fields_hpp
