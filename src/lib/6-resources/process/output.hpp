#ifndef ca_resources_process_output_hpp
#define ca_resources_process_output_hpp

#include "6-resources/process/basic_output.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PROCESS ------------------------------------------------------------

	namespace process {


		// -- OUTPUT ---------------------------------------------------------

		/* @DOC What command::output gathered, on the heap (see basic_output). */
		using output = ca::process::basic_output<>;

	} // namespace process

} // namespace ca

#endif // ca_resources_process_output_hpp
