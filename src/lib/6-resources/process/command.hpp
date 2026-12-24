#ifndef ca_resources_process_command_hpp
#define ca_resources_process_command_hpp

#include "6-resources/process/basic_command.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PROCESS ------------------------------------------------------------

	namespace process {


		// -- COMMAND --------------------------------------------------------

		/* @DOC A program to run as a child process, its texts on the heap (see basic_command). */
		using command = ca::process::basic_command<>;

	} // namespace process

} // namespace ca

#endif // ca_resources_process_command_hpp
