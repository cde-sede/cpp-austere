#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/fill_bytes.hpp"
#include "1-primitives/utility/offset_of.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/pe/headers.hpp"
#include "3-system/pe/section_header.hpp"
#include "3-system/pe/tables.hpp"
#include "6-resources/dl/impl/thread_image.hpp"


namespace {

	constexpr ca::u64 BASE         = 0x180000000U;
	constexpr ca::u32 PAGE         = 0x1000U;
	constexpr ca::u32 FILE_ALIGN   = 0x200U;
	constexpr ca::u32 HEADERS_SIZE = 0x400U;
	constexpr ca::u32 HEADERS_AT   = 0x40U;
	constexpr ca::usz MAX_SIZE     = ca::usz{1U} << 28U;

	/* DYNAMIC_BASE and NX_COMPAT, and the console subsystem. */
	constexpr ca::u16 LIBRARY_FLAGS = 0x140U;
	constexpr ca::u16 SUBSYSTEM     = 3U;

	/* Its one section, up to the bytes the blocks start with; no function to call, so _callbacks
	   stays an empty list. */
	struct contents final {

			using self = contents;

			ca::pe::thread_table _table;
			ca::u64 _index;
			ca::u64 _callbacks;
			ca::pe::relocation_block _relocations;
			ca::u16 _relocated[4];

	}; // struct contents

	constexpr ca::u32 START_AT = (sizeof(contents) + 63U) / 64U * 64U;

	constexpr auto rounded(const ca::u32 value, const ca::u32 align) noexcept -> ca::u32 {
		return (value + align - 1U) / align * align;
	}

	constexpr auto address_at(const ca::u32 offset) noexcept -> ca::u16 {
		return static_cast<ca::u16>(ca::pe::relocation_block::ADDRESS << 12U | offset);
	}

} // namespace


[[nodiscard]] auto ca::dl::impl::make_thread_image(const ca::span<const ca::byte> start, const ca::u32 zeros_size, const ca::u32 flags) noexcept -> ca::result<ca::dynamic_array<ca::byte>> {

	if (start.size() > MAX_SIZE) [[unlikely]]
		return ca::failure{ca::errc::no_space};
	const ca::u32 size = START_AT + static_cast<ca::u32>(start.size());
	const ca::u32 file_size = rounded(size, FILE_ALIGN);
	ca::dynamic_array<ca::byte> file{};
	auto sized = file.resize(HEADERS_SIZE + file_size);
	if (!sized) [[unlikely]]
		return sized.propagate();
	ca::fill_bytes(file.data(), 0U, file.size());

	file.data()[0] = 'M';
	file.data()[1] = 'Z';
	*reinterpret_cast<ca::u32*>(file.data() + 0x3CU) = HEADERS_AT;
	auto& headers = *reinterpret_cast<ca::pe::headers*>(file.data() + HEADERS_AT);
	      headers._signature = ca::pe::headers::SIGNATURE;
	        headers._machine = ca::pe::machines::x86_64;
	  headers._section_count = 1U;
	  headers._optional_size = sizeof(ca::pe::headers) - 24U;
	          headers._flags = ca::pe::image_flags::executable | ca::pe::image_flags::library | ca::pe::image_flags::large_addresses;
	          headers._magic = ca::pe::headers::PE32_PLUS;
	      headers._data_size = file_size;
	           headers._base = BASE;
	  headers._section_align = PAGE;
	     headers._file_align = FILE_ALIGN;
	    headers._versions[0] = 6U;
	    headers._versions[4] = 6U;
	     headers._image_size = PAGE + rounded(size, PAGE);
	   headers._headers_size = HEADERS_SIZE;
	      headers._subsystem = SUBSYSTEM;
	  headers._library_flags = LIBRARY_FLAGS;
	headers._directory_count = ca::pe::directories::count;

	headers._directories[ca::pe::directories::thread_locals] = ca::pe::directory{PAGE, sizeof(ca::pe::thread_table)};
	  headers._directories[ca::pe::directories::relocations] = ca::pe::directory{PAGE + ca_offset_of(contents, _relocations), sizeof(ca::pe::relocation_block) + sizeof(contents::_relocated)};

	auto& section = *reinterpret_cast<ca::pe::section_header*>(file.data() + HEADERS_AT + sizeof(ca::pe::headers));
	ca::copy_bytes(section._name, ".data", 5U);
	section._memory_size = size;
	     section._offset = PAGE;
	  section._file_size = file_size;
	section._file_offset = HEADERS_SIZE;
	      section._flags = ca::pe::section_flags::initialized_data | ca::pe::section_flags::read | ca::pe::section_flags::write;

	auto& data = *reinterpret_cast<contents*>(file.data() + HEADERS_SIZE);
	     data._table._begin = BASE + PAGE + START_AT;
	       data._table._end = BASE + PAGE + size;
	     data._table._index = BASE + PAGE + ca_offset_of(contents, _index);
	 data._table._callbacks = BASE + PAGE + ca_offset_of(contents, _callbacks);
	data._table._zeros_size = zeros_size;
	     data._table._flags = flags;
	      data._relocations = ca::pe::relocation_block{PAGE, sizeof(ca::pe::relocation_block) + sizeof(contents::_relocated)};
	for (ca::u32 i = 0U; i < 4U; ++i)
		data._relocated[i] = address_at(i * static_cast<ca::u32>(sizeof(ca::u64)));
	ca::copy_bytes(file.data() + HEADERS_SIZE + START_AT, start.data(), start.size());
	return file;
}
