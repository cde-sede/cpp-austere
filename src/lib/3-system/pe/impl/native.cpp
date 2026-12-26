#include "1-primitives/config/platform.hpp"

#if ca_platform(windows)

#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/impl/windows_error.hpp"
#include "3-system/file/impl/handle_of.hpp"
#include "3-system/file/impl/wide_path.hpp"
#include "3-system/pe/impl/native.hpp"

#include <windows.h>


static constexpr DWORD PATH_CAPACITY = ca::sys::impl::WIDE_PATH_CAPACITY;

static auto image_size(const void* const base) noexcept -> ca::usz {

	const auto* const bytes = static_cast<const ca::byte*>(base);
	const auto* const dos = static_cast<const IMAGE_DOS_HEADER*>(base);
	return reinterpret_cast<const IMAGE_NT_HEADERS64*>(bytes + dos->e_lfanew)->OptionalHeader.SizeOfImage;
}


// -- MAPPING ----------------------------------------------------------------

/* The descriptor may only read; the mapping has to be allowed to execute. */
[[nodiscard]] auto ca::pe::impl::map_file(const int fd) noexcept -> ca::result<ca::span<ca::byte>> {

	const auto handle = ca::sys::impl::handle_of(fd);
	if (!handle) [[unlikely]]
		return handle.propagate();
	const HANDLE file = ::ReOpenFile(*handle, GENERIC_READ | GENERIC_EXECUTE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, 0U);
	if (file == INVALID_HANDLE_VALUE) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	const HANDLE section = ::CreateFileMappingW(file, nullptr, PAGE_EXECUTE_READ | SEC_IMAGE, 0U, 0U, nullptr);
	if (section == nullptr) {
		const ca::error error = ca::sys::impl::windows_error();
		::CloseHandle(file);
		return ca::failure{error};
	}
	void* const view = ::MapViewOfFile(section, FILE_MAP_READ | FILE_MAP_EXECUTE, 0U, 0U, 0U);
	const ca::error error = view == nullptr ? ca::sys::impl::windows_error() : ca::error{};
	::CloseHandle(section);
	::CloseHandle(file);
	if (view == nullptr) [[unlikely]]
		return ca::failure{error};
	return ca::span<ca::byte>{static_cast<ca::byte*>(view), image_size(view)};
}

[[nodiscard]] auto ca::pe::impl::unmap_file(const ca::span<ca::byte> image) noexcept -> ca::result<void> {

	if (::UnmapViewOfFile(image.data()) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return {};
}

[[nodiscard]] auto ca::pe::impl::is_system_file(const int fd) noexcept -> bool {

	const auto handle = ca::sys::impl::handle_of(fd);
	wchar_t path[PATH_CAPACITY];
	wchar_t system[MAX_PATH];
	if (!handle)
		return false;
	const DWORD path_size = ::GetFinalPathNameByHandleW(*handle, path, PATH_CAPACITY, 0U);
	const UINT size = ::GetSystemWindowsDirectoryW(system, MAX_PATH);
	if (path_size == 0U || path_size >= PATH_CAPACITY || size == 0U || size >= MAX_PATH)
		return false;
	const wchar_t* const start = path + (path_size > 4U && path[0] == L'\\' && path[2] == L'?' ? 4 : 0);
	const DWORD left = path_size - static_cast<DWORD>(start - path);
	return left > size && start[size] == L'\\' && ::CompareStringOrdinal(start, static_cast<int>(size), system, static_cast<int>(size), TRUE) == CSTR_EQUAL;
}

auto ca::pe::impl::flush_code(const ca::span<const ca::byte> image) noexcept -> void {
	::FlushInstructionCache(::GetCurrentProcess(), image.data(), image.size());
}


// -- UNWINDING --------------------------------------------------------------

[[nodiscard]] auto ca::pe::impl::add_functions(const ca::byte* const entries, const ca::usz size, const ca::byte* const base) noexcept -> bool {

	auto* const table = reinterpret_cast<RUNTIME_FUNCTION*>(const_cast<ca::byte*>(entries));
	return ::RtlAddFunctionTable(table, static_cast<DWORD>(size / sizeof(RUNTIME_FUNCTION)), reinterpret_cast<DWORD64>(base)) != 0;
}

auto ca::pe::impl::remove_functions(const ca::byte* const entries) noexcept -> void {
	::RtlDeleteFunctionTable(reinterpret_cast<RUNTIME_FUNCTION*>(const_cast<ca::byte*>(entries)));
}


// -- THE PROGRAM ------------------------------------------------------------

[[nodiscard]] auto ca::pe::impl::program(void) noexcept -> ca::span<const ca::byte> {

	const HMODULE module = ::GetModuleHandleW(nullptr);
	return ca::span<const ca::byte>{reinterpret_cast<const ca::byte*>(module), image_size(module)};
}

[[nodiscard]] auto ca::pe::impl::program_directory(char (&into)[DIRECTORY_CAPACITY]) noexcept -> ca::result<ca::usz> {

	wchar_t path[PATH_CAPACITY];
	DWORD size = ::GetModuleFileNameW(nullptr, path, PATH_CAPACITY);
	if (size == 0U) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	if (size >= PATH_CAPACITY) [[unlikely]]
		return ca::failure{ca::errc::name_too_long};
	while (size > 0U && path[size - 1U] != L'\\' && path[size - 1U] != L'/')
		--size;
	const int written = ::WideCharToMultiByte(CP_UTF8, 0U, path, size > 0U ? static_cast<int>(size - 1U) : 0, into, static_cast<int>(DIRECTORY_CAPACITY) - 1, nullptr, nullptr);
	if (written == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	into[written] = '\0';
	return static_cast<ca::usz>(written);
}


// -- MODULES ----------------------------------------------------------------

/* Without the dialog boxes Windows may show for a missing or broken library. */
static auto load_library(const wchar_t* const name, const DWORD flags) noexcept -> HMODULE {

	DWORD previous = 0U;
	const bool quiet = ::SetThreadErrorMode(SEM_FAILCRITICALERRORS | SEM_NOOPENFILEERRORBOX, &previous) != 0;
	const HMODULE module = ::LoadLibraryExW(name, nullptr, flags);
	const DWORD error = ::GetLastError();
	if (quiet)
		::SetThreadErrorMode(previous, nullptr);
	::SetLastError(error);
	return module;
}

[[nodiscard]] auto ca::pe::impl::loaded_module(const char* const name) noexcept -> void* {

	wchar_t wide[ca::sys::impl::WIDE_PATH_CAPACITY];
	HMODULE module = nullptr;
	if (!ca::sys::impl::wide_path(name, wide) || ::GetModuleHandleExW(0U, wide, &module) == 0)
		return nullptr;
	return module;
}

[[nodiscard]] auto ca::pe::impl::system_module(const char* const name) noexcept -> void* {

	wchar_t wide[ca::sys::impl::WIDE_PATH_CAPACITY];
	if (!ca::sys::impl::wide_path(name, wide))
		return nullptr;
	return load_library(wide, LOAD_LIBRARY_SEARCH_SYSTEM32);
}

[[nodiscard]] auto ca::pe::impl::open_module(const char* const name) noexcept -> ca::result<void*> {

	wchar_t wide[ca::sys::impl::WIDE_PATH_CAPACITY];
	const auto converted = ca::sys::impl::wide_path(name, wide);
	if (!converted) [[unlikely]]
		return converted.propagate();
	bool is_path = false;
	for (const char* c = name; *c != '\0'; ++c)
		is_path = is_path || *c == '/' || *c == '\\' || *c == ':';
	wchar_t full[PATH_CAPACITY];
	if (is_path) {
		const DWORD size = ::GetFullPathNameW(wide, PATH_CAPACITY, full, nullptr);
		if (size == 0U) [[unlikely]]
			return ca::failure{ca::sys::impl::windows_error()};
		if (size >= PATH_CAPACITY) [[unlikely]]
			return ca::failure{ca::errc::name_too_long};
	}
	const HMODULE module = is_path ? load_library(full, LOAD_WITH_ALTERED_SEARCH_PATH) : load_library(wide, 0U);
	if (module == nullptr)
		return ca::failure{ca::sys::impl::windows_error()};
	return static_cast<void*>(module);
}

[[nodiscard]] auto ca::pe::impl::free_module(void* const module) noexcept -> ca::result<void> {

	if (::FreeLibrary(static_cast<HMODULE>(module)) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return {};
}

[[nodiscard]] auto ca::pe::impl::module_symbol(void* const module, const char* const name) noexcept -> void* {
	return reinterpret_cast<void*>(::GetProcAddress(static_cast<HMODULE>(module), name));
}

[[nodiscard]] auto ca::pe::impl::module_symbol(void* const module, const ca::u32 ordinal) noexcept -> void* {
	return reinterpret_cast<void*>(::GetProcAddress(static_cast<HMODULE>(module), reinterpret_cast<const char*>(static_cast<ca::usz>(ordinal & 0xFFFFU))));
}


// -- MODULES MADE HERE ------------------------------------------------------

static auto write_file(const wchar_t* const path, const ca::span<const ca::byte> bytes) noexcept -> bool {

	const HANDLE file = ::CreateFileW(path, GENERIC_WRITE, 0U, nullptr, CREATE_ALWAYS, FILE_ATTRIBUTE_TEMPORARY, nullptr);
	if (file == INVALID_HANDLE_VALUE)
		return false;
	DWORD written = 0U;
	const bool done = ::WriteFile(file, bytes.data(), static_cast<DWORD>(bytes.size()), &written, nullptr) != 0 && written == bytes.size();
	const DWORD error = done ? DWORD{ERROR_SUCCESS} : ::GetLastError();
	::CloseHandle(file);
	::SetLastError(error);
	return done;
}

[[nodiscard]] auto ca::pe::impl::load_bytes(const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::span<const ca::byte>> {

	wchar_t directory[MAX_PATH + 1U];
	wchar_t path[MAX_PATH];
	const DWORD size = ::GetTempPathW(MAX_PATH + 1U, directory);
	if (size == 0U || size > MAX_PATH || ::GetTempFileNameW(directory, L"ca", 0U, path) == 0U) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	const HMODULE module = write_file(path, bytes) ? load_library(path, LOAD_WITH_ALTERED_SEARCH_PATH) : nullptr;
	if (module == nullptr) [[unlikely]] {
		const ca::error error = ca::sys::impl::windows_error();
		::DeleteFileW(path);
		return ca::failure{error};
	}
	return ca::span<const ca::byte>{reinterpret_cast<const ca::byte*>(module), image_size(module)};
}

[[nodiscard]] auto ca::pe::impl::free_bytes(const ca::byte* const image) noexcept -> ca::result<void> {

	const HMODULE module = reinterpret_cast<HMODULE>(const_cast<ca::byte*>(image));
	wchar_t path[PATH_CAPACITY];
	const DWORD size = ::GetModuleFileNameW(module, path, PATH_CAPACITY);
	const auto freed = ca::pe::impl::free_module(module);
	if (!freed) [[unlikely]]
		return freed;
	if (size != 0U && size < PATH_CAPACITY && ::DeleteFileW(path) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return {};
}

#endif
