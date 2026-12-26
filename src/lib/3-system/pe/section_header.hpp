#ifndef ca_system_pe_section_header_hpp
#define ca_system_pe_section_header_hpp

#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PE -----------------------------------------------------------------

	namespace pe {


		// -- SECTION FLAGS --------------------------------------------------

		/* @DOC section_header::_flags (IMAGE_SCN_*). */
		namespace section_flags {

			inline constexpr ca::u32 code             = 0x20U;
			inline constexpr ca::u32 initialized_data = 0x40U;
			inline constexpr ca::u32 execute          = 0x20000000U;
			inline constexpr ca::u32 read             = 0x40000000U;
			inline constexpr ca::u32 write            = 0x80000000U;

		} // namespace section_flags


		// -- SECTION HEADER -------------------------------------------------

		/* @DOC A section of an image (IMAGE_SECTION_HEADER): _offset and _memory_size say where it
		   is mapped, _file_offset and _file_size where its bytes come from. */
		struct section_header final {

				using self = ca::pe::section_header;

				char _name[8];
				ca::u32 _memory_size;
				ca::u32 _offset;
				ca::u32 _file_size;
				ca::u32 _file_offset;
				ca::u32 _relocations_offset;
				ca::u32 _lines_offset;
				ca::u16 _relocation_count;
				ca::u16 _line_count;
				ca::u32 _flags;

		}; // struct section_header

	} // namespace pe

} // namespace ca

#endif // ca_system_pe_section_header_hpp
