#ifndef ca_system_pe_tables_hpp
#define ca_system_pe_tables_hpp

#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PE -----------------------------------------------------------------

	namespace pe {


		// -- EXPORT TABLE ---------------------------------------------------

		/* @DOC What a library exports (IMAGE_EXPORT_DIRECTORY), as offsets from its base: its own
		   name, the functions by ordinal, and the sorted names with the function of each. */
		struct export_table final {

				using self = ca::pe::export_table;

				ca::u32 _flags;
				ca::u32 _timestamp;
				ca::u16 _version[2];
				ca::u32 _name;
				ca::u32 _first_ordinal;
				ca::u32 _function_count;
				ca::u32 _name_count;
				ca::u32 _functions;
				ca::u32 _names;
				ca::u32 _name_functions;

		}; // struct export_table


		// -- IMPORT TABLE ---------------------------------------------------

		/* @DOC What an image imports from one library (IMAGE_IMPORT_DESCRIPTOR): the library's name,
		   the list of what is wanted (offsets of names, or ordinals under BY_ORDINAL, up to a 0)
		   and the slots their addresses go to. _wanted is 0 when the slots hold the list. */
		struct import_table final {

				using self = ca::pe::import_table;

				static constexpr ca::u64 BY_ORDINAL = 0x8000000000000000U;

				ca::u32 _wanted;
				ca::u32 _timestamp;
				ca::u32 _forwarders;
				ca::u32 _name;
				ca::u32 _slots;

		}; // struct import_table


		// -- THREAD TABLE ---------------------------------------------------

		/* @DOC The thread-local storage of an image (IMAGE_TLS_DIRECTORY64), in addresses rather than
		   offsets: the bytes a thread's block starts with, the variable that receives the index
		   the block is found by, and the functions called when a thread starts and ends, up to a
		   null one. */
		struct thread_table final {

				using self = ca::pe::thread_table;

				ca::u64 _begin;
				ca::u64 _end;
				ca::u64 _index;
				ca::u64 _callbacks;
				ca::u32 _zeros_size;
				ca::u32 _flags;

		}; // struct thread_table


		// -- RELOCATION BLOCK -----------------------------------------------

		/* @DOC The start of a run of base relocations (IMAGE_BASE_RELOCATION): 16-bit entries follow
		   up to _size bytes, block included, each a type in its 4 high bits and an offset from
		   _offset. */
		struct relocation_block final {

				using self = ca::pe::relocation_block;

				static constexpr ca::u32 PADDING = 0U;
				static constexpr ca::u32 ADDRESS = 10U;

				ca::u32 _offset;
				ca::u32 _size;

		}; // struct relocation_block

	} // namespace pe

} // namespace ca

#endif // ca_system_pe_tables_hpp
