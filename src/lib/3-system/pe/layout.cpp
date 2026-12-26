#include "1-primitives/config/platform.hpp"

#if ca_platform(windows)

#include "1-primitives/utility/offset_of.hpp"
#include "3-system/pe/headers.hpp"
#include "3-system/pe/section_header.hpp"
#include "3-system/pe/tables.hpp"

#include <windows.h>


static_assert(sizeof(ca::pe::headers) == sizeof(IMAGE_NT_HEADERS64));
static_assert(ca_offset_of(ca::pe::headers, _machine) == ca_offset_of(IMAGE_NT_HEADERS64, FileHeader.Machine));
static_assert(ca_offset_of(ca::pe::headers, _section_count) == ca_offset_of(IMAGE_NT_HEADERS64, FileHeader.NumberOfSections));
static_assert(ca_offset_of(ca::pe::headers, _optional_size) == ca_offset_of(IMAGE_NT_HEADERS64, FileHeader.SizeOfOptionalHeader));
static_assert(ca_offset_of(ca::pe::headers, _flags) == ca_offset_of(IMAGE_NT_HEADERS64, FileHeader.Characteristics));
static_assert(ca_offset_of(ca::pe::headers, _magic) == ca_offset_of(IMAGE_NT_HEADERS64, OptionalHeader));
static_assert(ca_offset_of(ca::pe::headers, _entry) == ca_offset_of(IMAGE_NT_HEADERS64, OptionalHeader.AddressOfEntryPoint));
static_assert(ca_offset_of(ca::pe::headers, _base) == ca_offset_of(IMAGE_NT_HEADERS64, OptionalHeader.ImageBase));
static_assert(ca_offset_of(ca::pe::headers, _section_align) == ca_offset_of(IMAGE_NT_HEADERS64, OptionalHeader.SectionAlignment));
static_assert(ca_offset_of(ca::pe::headers, _versions) == ca_offset_of(IMAGE_NT_HEADERS64, OptionalHeader.MajorOperatingSystemVersion));
static_assert(ca_offset_of(ca::pe::headers, _image_size) == ca_offset_of(IMAGE_NT_HEADERS64, OptionalHeader.SizeOfImage));
static_assert(ca_offset_of(ca::pe::headers, _headers_size) == ca_offset_of(IMAGE_NT_HEADERS64, OptionalHeader.SizeOfHeaders));
static_assert(ca_offset_of(ca::pe::headers, _library_flags) == ca_offset_of(IMAGE_NT_HEADERS64, OptionalHeader.DllCharacteristics));
static_assert(ca_offset_of(ca::pe::headers, _directory_count) == ca_offset_of(IMAGE_NT_HEADERS64, OptionalHeader.NumberOfRvaAndSizes));
static_assert(ca_offset_of(ca::pe::headers, _directories) == ca_offset_of(IMAGE_NT_HEADERS64, OptionalHeader.DataDirectory));
static_assert(ca::pe::headers::SIGNATURE == IMAGE_NT_SIGNATURE && ca::pe::headers::PE32_PLUS == IMAGE_NT_OPTIONAL_HDR64_MAGIC);

static_assert(sizeof(ca::pe::section_header) == sizeof(IMAGE_SECTION_HEADER));
static_assert(ca_offset_of(ca::pe::section_header, _offset) == ca_offset_of(IMAGE_SECTION_HEADER, VirtualAddress));
static_assert(ca_offset_of(ca::pe::section_header, _file_size) == ca_offset_of(IMAGE_SECTION_HEADER, SizeOfRawData));
static_assert(ca_offset_of(ca::pe::section_header, _file_offset) == ca_offset_of(IMAGE_SECTION_HEADER, PointerToRawData));
static_assert(ca_offset_of(ca::pe::section_header, _flags) == ca_offset_of(IMAGE_SECTION_HEADER, Characteristics));

static_assert(sizeof(ca::pe::export_table) == sizeof(IMAGE_EXPORT_DIRECTORY));
static_assert(ca_offset_of(ca::pe::export_table, _name) == ca_offset_of(IMAGE_EXPORT_DIRECTORY, Name));
static_assert(ca_offset_of(ca::pe::export_table, _first_ordinal) == ca_offset_of(IMAGE_EXPORT_DIRECTORY, Base));
static_assert(ca_offset_of(ca::pe::export_table, _functions) == ca_offset_of(IMAGE_EXPORT_DIRECTORY, AddressOfFunctions));
static_assert(ca_offset_of(ca::pe::export_table, _name_functions) == ca_offset_of(IMAGE_EXPORT_DIRECTORY, AddressOfNameOrdinals));

static_assert(sizeof(ca::pe::import_table) == sizeof(IMAGE_IMPORT_DESCRIPTOR));
static_assert(ca_offset_of(ca::pe::import_table, _name) == ca_offset_of(IMAGE_IMPORT_DESCRIPTOR, Name));
static_assert(ca_offset_of(ca::pe::import_table, _slots) == ca_offset_of(IMAGE_IMPORT_DESCRIPTOR, FirstThunk));
static_assert(ca::pe::import_table::BY_ORDINAL == IMAGE_ORDINAL_FLAG64);

static_assert(sizeof(ca::pe::thread_table) == sizeof(IMAGE_TLS_DIRECTORY64));
static_assert(ca_offset_of(ca::pe::thread_table, _index) == ca_offset_of(IMAGE_TLS_DIRECTORY64, AddressOfIndex));
static_assert(ca_offset_of(ca::pe::thread_table, _callbacks) == ca_offset_of(IMAGE_TLS_DIRECTORY64, AddressOfCallBacks));
static_assert(ca_offset_of(ca::pe::thread_table, _zeros_size) == ca_offset_of(IMAGE_TLS_DIRECTORY64, SizeOfZeroFill));

static_assert(sizeof(ca::pe::relocation_block) == sizeof(IMAGE_BASE_RELOCATION));
static_assert(ca::pe::relocation_block::PADDING == IMAGE_REL_BASED_ABSOLUTE && ca::pe::relocation_block::ADDRESS == IMAGE_REL_BASED_DIR64);

static_assert(ca::pe::directories::exports == IMAGE_DIRECTORY_ENTRY_EXPORT && ca::pe::directories::imports == IMAGE_DIRECTORY_ENTRY_IMPORT);
static_assert(ca::pe::directories::exceptions == IMAGE_DIRECTORY_ENTRY_EXCEPTION && ca::pe::directories::relocations == IMAGE_DIRECTORY_ENTRY_BASERELOC);
static_assert(ca::pe::directories::thread_locals == IMAGE_DIRECTORY_ENTRY_TLS && ca::pe::directories::managed_code == IMAGE_DIRECTORY_ENTRY_COM_DESCRIPTOR);
static_assert(ca::pe::directories::count == IMAGE_NUMBEROF_DIRECTORY_ENTRIES);

static_assert(ca::pe::machines::x86_64 == IMAGE_FILE_MACHINE_AMD64 && ca::pe::machines::aarch64 == IMAGE_FILE_MACHINE_ARM64);
static_assert(ca::pe::image_flags::relocations_stripped == IMAGE_FILE_RELOCS_STRIPPED && ca::pe::image_flags::library == IMAGE_FILE_DLL);
static_assert(ca::pe::image_flags::executable == IMAGE_FILE_EXECUTABLE_IMAGE && ca::pe::image_flags::large_addresses == IMAGE_FILE_LARGE_ADDRESS_AWARE);
static_assert(ca::pe::section_flags::execute == IMAGE_SCN_MEM_EXECUTE && ca::pe::section_flags::read == IMAGE_SCN_MEM_READ);
static_assert(ca::pe::section_flags::write == static_cast<ca::u32>(IMAGE_SCN_MEM_WRITE));
static_assert(ca::pe::section_flags::code == IMAGE_SCN_CNT_CODE && ca::pe::section_flags::initialized_data == IMAGE_SCN_CNT_INITIALIZED_DATA);

#endif
