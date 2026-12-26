#ifndef ca_resources_dl_impl_supplier_hpp
#define ca_resources_dl_impl_supplier_hpp

#include "2-vocabulary/result.hpp"
#include "5-collections/string/str.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DL -----------------------------------------------------------------

	namespace dl {


		// -- SUPPLIER -------------------------------------------------------

		namespace impl {

			struct object;

			/* @DOC A library a PE object names in its imports or forwarders, under the name it gives:
			   one ca's loader mapped, or a module of the system's. */
			struct supplier final {

					using self = ca::dl::impl::supplier;

					ca::str _name;
					ca::dl::impl::object* _object;
					void* _module;

					/* @DOC Frees its name; the library is the loader's to release. */
					[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {
						return _name.cleanup();
					}

			}; // struct supplier

		} // namespace impl

	} // namespace dl

} // namespace ca

#endif // ca_resources_dl_impl_supplier_hpp
