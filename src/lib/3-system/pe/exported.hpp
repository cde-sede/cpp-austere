#ifndef ca_system_pe_exported_hpp
#define ca_system_pe_exported_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/sv/str.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PE -----------------------------------------------------------------

	namespace pe {


		// -- EXPORTED -------------------------------------------------------

		/* @DOC What a library exports under a name or an ordinal: its address in memory, or, with a
		   non-empty _forwarder, the export of another library it stands for: `library.name` or
		   `library.#ordinal`, the library without its .dll. */
		struct exported final {

				using self = ca::pe::exported;

				ca::usz _address;
				ca::sv::str _forwarder;

		}; // struct exported

	} // namespace pe

} // namespace ca

#endif // ca_system_pe_exported_hpp
