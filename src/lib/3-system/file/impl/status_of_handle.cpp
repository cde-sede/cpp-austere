#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/i64.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/impl/windows_error.hpp"
#include "3-system/file/impl/status_of_handle.hpp"
#include "3-system/file/impl/wide_path.hpp"

#if ca_platform(windows)

#include <windows.h>


/* 100 ns ticks since 1601 to nanoseconds since 1970. */
static auto nanoseconds_of(const LARGE_INTEGER& time) noexcept -> ca::i64 {
	return (time.QuadPart - 116444736000000000) * 100;
}

static auto joined(const DWORD high, const DWORD low) noexcept -> ca::u64 {
	return static_cast<ca::u64>(high) << 32U | low;
}

static auto is_symlink(void* const handle, const DWORD attributes) noexcept -> bool {

	if ((attributes & FILE_ATTRIBUTE_REPARSE_POINT) == 0U)
		return false;
	FILE_ATTRIBUTE_TAG_INFO tag{};
	return ::GetFileInformationByHandleEx(handle, FileAttributeTagInfo, &tag, sizeof(tag)) != 0
		&& (tag.ReparseTag == IO_REPARSE_TAG_SYMLINK || tag.ReparseTag == IO_REPARSE_TAG_MOUNT_POINT);
}

[[nodiscard]] auto ca::sys::impl::status_of_handle(void* const handle) noexcept -> ca::result<ca::sys::file_status> {

	::SetLastError(NO_ERROR);
	const DWORD type = ::GetFileType(handle);
	if (type == FILE_TYPE_UNKNOWN && ::GetLastError() != NO_ERROR) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	if (type != FILE_TYPE_DISK) {
		const ca::sys::file_kind kind = type == FILE_TYPE_PIPE ? ca::sys::file_kind::fifo
			: type == FILE_TYPE_CHAR ? ca::sys::file_kind::character_device : ca::sys::file_kind::unknown;
		return ca::sys::file_status{kind, 0666U, 0U, 0U, 0U, 1U, 0U, 0U, 0, 0, 0};
	}
	BY_HANDLE_FILE_INFORMATION file{};
	FILE_BASIC_INFO basic{};
	if (::GetFileInformationByHandle(handle, &file) == 0
		|| ::GetFileInformationByHandleEx(handle, FileBasicInfo, &basic, sizeof(basic)) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	const bool directory = (file.dwFileAttributes & FILE_ATTRIBUTE_DIRECTORY) != 0U;
	const bool read_only = (file.dwFileAttributes & FILE_ATTRIBUTE_READONLY) != 0U;
	return ca::sys::file_status{
		is_symlink(handle, file.dwFileAttributes) ? ca::sys::file_kind::symlink
			: directory ? ca::sys::file_kind::directory : ca::sys::file_kind::regular,
		directory ? 0777U : read_only ? 0444U : 0666U,
		joined(file.nFileSizeHigh, file.nFileSizeLow),
		joined(file.nFileIndexHigh, file.nFileIndexLow),
		file.dwVolumeSerialNumber,
		file.nNumberOfLinks,
		0U,
		0U,
		nanoseconds_of(basic.LastAccessTime),
		nanoseconds_of(basic.LastWriteTime),
		nanoseconds_of(basic.ChangeTime),
	};
}

[[nodiscard]] auto ca::sys::impl::status_of_path(const char* const path, const bool follow) noexcept -> ca::result<ca::sys::file_status> {

	wchar_t wide[ca::sys::impl::WIDE_PATH_CAPACITY];
	auto converted = ca::sys::impl::wide_path(path, wide);
	if (!converted) [[unlikely]]
		return converted.propagate();
	const DWORD flags = FILE_FLAG_BACKUP_SEMANTICS | (follow ? 0U : FILE_FLAG_OPEN_REPARSE_POINT);
	const HANDLE handle = ::CreateFileW(wide, FILE_READ_ATTRIBUTES, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, OPEN_EXISTING, flags, nullptr);
	if (handle == INVALID_HANDLE_VALUE) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	auto status = ca::sys::impl::status_of_handle(handle);
	::CloseHandle(handle);
	return status;
}

#endif
