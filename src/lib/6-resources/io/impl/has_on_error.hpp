#ifndef ca_resources_io_impl_has_on_error_hpp
#define ca_resources_io_impl_has_on_error_hpp

#include "2-vocabulary/error.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		class reactor;


		// -- HAS ON ERROR ---------------------------------------------------

		namespace impl {

			/* @DOC A signal_watcher or file_watcher told when its descriptor cannot be read. */
			template <typename Self>
			concept has_on_error = requires (Self& self, ca::io::reactor& r, const ca::error error) { self.on_error(r, error); };

		} // namespace impl

	} // namespace io

} // namespace ca

#endif // ca_resources_io_impl_has_on_error_hpp
