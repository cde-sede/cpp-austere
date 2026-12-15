#ifndef ca_resources_dl_foreign_binding_hpp
#define ca_resources_dl_foreign_binding_hpp


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DL -----------------------------------------------------------------

	namespace dl {


		// -- FOREIGN BINDING ------------------------------------------------

		/* @DOC Who may bind to the symbols of a dl::foreign_library: local, only what it
		   loads itself (RTLD_LOCAL); global, every library the host's loader loads later
		   (RTLD_GLOBAL). */
		enum class foreign_binding {
			local,
			global,
		};

	} // namespace dl

} // namespace ca

#endif // ca_resources_dl_foreign_binding_hpp
