#include "1-primitives/integers/u16.hpp"
#include "3-system/pe/image.hpp"


/* Where the DOS header keeps the offset of the others (e_lfanew). */
static constexpr ca::usz DOS_HEADER_SIZE = 64U;
static constexpr ca::usz HEADERS_OFFSET = 60U;


// -- LIFECYCLE --------------------------------------------------------------

[[nodiscard]] auto ca::pe::image::at(const ca::span<const ca::byte> bytes) noexcept -> ca::optional<ca::pe::image> {

	using none = ca::optional<ca::pe::image>;

	if (bytes.size() < DOS_HEADER_SIZE || bytes.data()[0] != 'M' || bytes.data()[1] != 'Z')
		return none{};
	const ca::u32 offset = *reinterpret_cast<const ca::u32*>(bytes.data() + HEADERS_OFFSET);
	if (offset % alignof(ca::pe::headers) != 0U || offset > bytes.size() || bytes.size() - offset < sizeof(ca::pe::headers))
		return none{};
	const auto& headers = *reinterpret_cast<const ca::pe::headers*>(bytes.data() + offset);
	if (headers._signature != ca::pe::headers::SIGNATURE || headers._magic != ca::pe::headers::PE32_PLUS || headers._image_size > bytes.size())
		return none{};
	return none{ca::pe::image{bytes, headers}};
}


// -- ACCESSORS --------------------------------------------------------------

[[nodiscard]] auto ca::pe::image::sections(void) const noexcept -> ca::borrowed_slice<const ca::pe::section_header> {

	if (_bytes.empty())
		return {};
	const ca::u64 offset = static_cast<ca::u64>(reinterpret_cast<const ca::byte*>(&_headers->_magic) - _bytes.data()) + _headers->_optional_size;
	const auto* const first = this->_table<ca::pe::section_header>(offset, _headers->_section_count);
	return first != nullptr ? ca::borrowed_slice<const ca::pe::section_header>{first, _headers->_section_count} : ca::borrowed_slice<const ca::pe::section_header>{};
}

[[nodiscard]] auto ca::pe::image::directory(const ca::u32 index) const noexcept -> ca::span<const ca::byte> {

	if (index >= ca::pe::directories::count || index >= _headers->_directory_count)
		return {};
	const ca::pe::directory& entry = _headers->_directories[index];
	if (entry._offset == 0U)
		return {};
	const ca::byte* const data = this->at_offset(entry._offset, entry._size);
	return data != nullptr ? ca::span<const ca::byte>{data, entry._size} : ca::span<const ca::byte>{};
}

[[nodiscard]] auto ca::pe::image::name(void) const noexcept -> ca::sv::str {

	const ca::pe::export_table* const table = this->_exports();
	return table != nullptr ? this->string(table->_name) : ca::sv::str{};
}

[[nodiscard]] auto ca::pe::image::imports(void) const noexcept -> ca::borrowed_slice<const ca::pe::import_table> {

	const auto bytes = this->directory(ca::pe::directories::imports);
	if (bytes.empty() || reinterpret_cast<ca::usz>(bytes.data()) % alignof(ca::pe::import_table) != 0U)
		return {};
	const auto* const first = reinterpret_cast<const ca::pe::import_table*>(bytes.data());
	const ca::usz limit = static_cast<ca::usz>(_bytes.data() + _bytes.size() - bytes.data()) / sizeof(ca::pe::import_table);
	ca::usz count = 0U;
	while (count < limit && first[count]._name != 0U && first[count]._slots != 0U)
		++count;
	return ca::borrowed_slice<const ca::pe::import_table>{first, count};
}

[[nodiscard]] auto ca::pe::image::thread_locals(void) const noexcept -> ca::optional<const ca::pe::thread_table&> {

	using found = ca::optional<const ca::pe::thread_table&>;

	const auto bytes = this->directory(ca::pe::directories::thread_locals);
	if (bytes.size() < sizeof(ca::pe::thread_table) || reinterpret_cast<ca::usz>(bytes.data()) % alignof(ca::pe::thread_table) != 0U)
		return found{};
	return found{*reinterpret_cast<const ca::pe::thread_table*>(bytes.data())};
}


// -- METHODS ----------------------------------------------------------------

[[nodiscard]] auto ca::pe::image::at_offset(const ca::u64 offset, const ca::u64 size, const ca::u64 align) const noexcept -> const ca::byte* {

	if (offset > _bytes.size() || size > _bytes.size() - offset)
		return nullptr;
	const ca::byte* const address = _bytes.data() + offset;
	return reinterpret_cast<ca::usz>(address) % align == 0U ? address : nullptr;
}

[[nodiscard]] auto ca::pe::image::string(const ca::u64 offset) const noexcept -> ca::sv::str {

	if (offset >= _bytes.size())
		return {};
	const char* const text = reinterpret_cast<const char*>(_bytes.data() + offset);
	const ca::usz limit = _bytes.size() - static_cast<ca::usz>(offset);
	ca::usz size = 0U;
	while (size < limit && text[size] != '\0')
		++size;
	return size < limit ? ca::sv::str{text, size} : ca::sv::str{};
}

[[nodiscard]] auto ca::pe::image::words(const ca::u64 offset) const noexcept -> ca::borrowed_slice<const ca::u64> {

	const ca::u64* const first = this->_table<ca::u64>(offset);
	if (first == nullptr)
		return {};
	const ca::usz limit = (_bytes.size() - static_cast<ca::usz>(offset)) / sizeof(ca::u64);
	ca::usz count = 0U;
	while (count < limit && first[count] != 0U)
		++count;
	return ca::borrowed_slice<const ca::u64>{first, count};
}

/* The names are sorted by their bytes. */
[[nodiscard]] auto ca::pe::image::find(const ca::sv::str name) const noexcept -> ca::optional<ca::pe::exported> {

	const ca::pe::export_table* const table = this->_exports();
	if (table == nullptr)
		return {};
	const ca::u32* const names = this->_table<ca::u32>(table->_names, table->_name_count);
	const ca::u16* const functions = this->_table<ca::u16>(table->_name_functions, table->_name_count);
	if (names == nullptr || functions == nullptr)
		return {};
	ca::u32 low = 0U;
	ca::u32 high = table->_name_count;
	while (low < high) {
		const ca::u32 middle = low + (high - low) / 2U;
		const int order = this->string(names[middle]).compare(name);
		if (order == 0)
			return this->_function(*table, functions[middle]);
		if (order < 0)
			low = middle + 1U;
		else
			high = middle;
	}
	return {};
}

[[nodiscard]] auto ca::pe::image::find(const ca::u32 ordinal) const noexcept -> ca::optional<ca::pe::exported> {

	const ca::pe::export_table* const table = this->_exports();
	if (table == nullptr || ordinal < table->_first_ordinal)
		return {};
	return this->_function(*table, ordinal - table->_first_ordinal);
}


// -- PRIVATE METHODS --------------------------------------------------------

[[nodiscard]] auto ca::pe::image::_exports(void) const noexcept -> const ca::pe::export_table* {

	const auto bytes = this->directory(ca::pe::directories::exports);
	if (bytes.size() < sizeof(ca::pe::export_table) || reinterpret_cast<ca::usz>(bytes.data()) % alignof(ca::pe::export_table) != 0U)
		return nullptr;
	return reinterpret_cast<const ca::pe::export_table*>(bytes.data());
}

/* An offset inside the export table is that of a forwarder's text. */
[[nodiscard]] auto ca::pe::image::_function(const ca::pe::export_table& table, const ca::u32 index) const noexcept -> ca::optional<ca::pe::exported> {

	const ca::u32* const functions = this->_table<ca::u32>(table._functions, table._function_count);
	if (functions == nullptr || index >= table._function_count || functions[index] == 0U || functions[index] >= _bytes.size())
		return {};
	const ca::u32 offset = functions[index];
	const ca::pe::directory& entry = _headers->_directories[ca::pe::directories::exports];
	const bool forwards = offset >= entry._offset && offset - entry._offset < entry._size;
	return ca::optional<ca::pe::exported>{ca::pe::exported{reinterpret_cast<ca::usz>(_bytes.data()) + offset, forwards ? this->string(offset) : ca::sv::str{}}};
}
