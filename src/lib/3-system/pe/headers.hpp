#ifndef ca_system_pe_headers_hpp
#define ca_system_pe_headers_hpp

#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PE -----------------------------------------------------------------

	namespace pe {


		// -- MACHINES -------------------------------------------------------

		/* @DOC The processor an image is for (IMAGE_FILE_MACHINE_*). */
		namespace machines {

			inline constexpr ca::u16 x86_64  = 0x8664U;
			inline constexpr ca::u16 aarch64 = 0xAA64U;

		} // namespace machines


		// -- IMAGE FLAGS ----------------------------------------------------

		/* @DOC headers::_flags (IMAGE_FILE_*). */
		namespace image_flags {

			inline constexpr ca::u16 relocations_stripped = 0x1U;
			inline constexpr ca::u16 executable           = 0x2U;
			inline constexpr ca::u16 large_addresses      = 0x20U;
			inline constexpr ca::u16 library              = 0x2000U;

		} // namespace image_flags


		// -- DIRECTORIES ----------------------------------------------------

		/* @DOC Indices of the data directories (IMAGE_DIRECTORY_ENTRY_*). */
		namespace directories {

			inline constexpr ca::u32 exports       = 0U;
			inline constexpr ca::u32 imports       = 1U;
			inline constexpr ca::u32 exceptions    = 3U;
			inline constexpr ca::u32 relocations   = 5U;
			inline constexpr ca::u32 thread_locals = 9U;
			inline constexpr ca::u32 managed_code  = 14U;
			inline constexpr ca::u32 count         = 16U;

		} // namespace directories


		// -- DIRECTORY ------------------------------------------------------

		/* @DOC Where a table is (IMAGE_DATA_DIRECTORY): its offset from the image's base and its
		   size, both 0 without one. */
		struct directory final {

				using self = ca::pe::directory;

				ca::u32 _offset;
				ca::u32 _size;

		}; // struct directory


		// -- HEADERS --------------------------------------------------------

		/* @DOC The headers of a 64-bit image (IMAGE_NT_HEADERS64): the signature, the COFF header
		   and the PE32+ optional header. */
		struct headers final {

				using self = ca::pe::headers;

				static constexpr ca::u32 SIGNATURE = 0x4550U;
				static constexpr ca::u16 PE32_PLUS = 0x20BU;

				ca::u32 _signature;
				ca::u16 _machine;
				ca::u16 _section_count;
				ca::u32 _timestamp;
				ca::u32 _symbols_offset;
				ca::u32 _symbol_count;
				ca::u16 _optional_size;
				ca::u16 _flags;
				ca::u16 _magic;
				ca::u8 _linker_version[2];
				ca::u32 _code_size;
				ca::u32 _data_size;
				ca::u32 _zeros_size;
				ca::u32 _entry;
				ca::u32 _code;
				ca::u64 _base;
				ca::u32 _section_align;
				ca::u32 _file_align;
				ca::u16 _versions[6];
				ca::u32 _reserved;
				ca::u32 _image_size;
				ca::u32 _headers_size;
				ca::u32 _checksum;
				ca::u16 _subsystem;
				ca::u16 _library_flags;
				ca::u64 _stack_reserve;
				ca::u64 _stack_commit;
				ca::u64 _heap_reserve;
				ca::u64 _heap_commit;
				ca::u32 _loader_flags;
				ca::u32 _directory_count;
				ca::pe::directory _directories[ca::pe::directories::count];

		}; // struct headers

	} // namespace pe

} // namespace ca

#endif // ca_system_pe_headers_hpp
