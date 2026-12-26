#ifndef ca_resources_dl_impl_thread_image_hpp
#define ca_resources_dl_impl_thread_image_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/array/dynamic_array.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DL -----------------------------------------------------------------

	namespace dl {


		// -- THREAD IMAGE ---------------------------------------------------

		namespace impl {

			/* @DOC The file of a DLL with nothing but thread-local storage: start, then zeros_size
			   zeros, aligned as flags say (pe::thread_table::_flags). Windows gives a block of
			   it to every thread, those running and those to come, of a DLL it loads itself and
			   of no other: the loader has it load this one, and uses its index and its blocks
			   for the library it mapped. */
			[[nodiscard]] auto make_thread_image(ca::span<const ca::byte> start, ca::u32 zeros_size, ca::u32 flags) noexcept -> ca::result<ca::dynamic_array<ca::byte>>;

		} // namespace impl

	} // namespace dl

} // namespace ca

#endif // ca_resources_dl_impl_thread_image_hpp
