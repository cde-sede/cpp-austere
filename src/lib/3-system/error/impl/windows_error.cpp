#include "1-primitives/config/platform.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/impl/windows_error.hpp"
#include "3-system/error/last_error.hpp"

#if ca_platform(windows)

#include <windows.h>


static auto translated(const DWORD code) noexcept -> ca::error {
	switch (code) {
		case ERROR_FILE_NOT_FOUND:
		case ERROR_PATH_NOT_FOUND:
		case ERROR_INVALID_DRIVE:
		case ERROR_INVALID_NAME:
		case ERROR_BAD_PATHNAME:
		case ERROR_BAD_NETPATH:
		case ERROR_BAD_NET_NAME:
		case ERROR_MOD_NOT_FOUND:
		case ERROR_PROC_NOT_FOUND:
			return ca::errc::no_entry;
		case ERROR_ACCESS_DENIED:
		case ERROR_WRITE_PROTECT:
		case ERROR_LOCK_VIOLATION:
		case ERROR_CANNOT_MAKE:
			return ca::errc::access_denied;
		case ERROR_SHARING_VIOLATION:
		case ERROR_BUSY:
			return ca::errc::busy;
		case ERROR_FILE_EXISTS:
		case ERROR_ALREADY_EXISTS:
			return ca::errc::exists;
		case ERROR_DIR_NOT_EMPTY:
			return ca::errc::not_empty;
		case ERROR_DIRECTORY:
			return ca::errc::not_a_directory;
		case ERROR_NOT_SAME_DEVICE:
			return ca::errc::cross_device;
		case ERROR_TOO_MANY_OPEN_FILES:
			return ca::errc::too_many_files;
		case ERROR_INVALID_HANDLE:
			return ca::errc::bad_descriptor;
		case ERROR_NOT_ENOUGH_MEMORY:
		case ERROR_OUTOFMEMORY:
		case ERROR_COMMITMENT_LIMIT:
			return ca::errc::out_of_memory;
		case ERROR_INVALID_PARAMETER:
		case ERROR_INVALID_ADDRESS:
		case ERROR_NEGATIVE_SEEK:
		case ERROR_NO_UNICODE_TRANSLATION:
		case ERROR_BAD_EXE_FORMAT:
		case ERROR_EXE_MACHINE_TYPE_MISMATCH:
		case ERROR_FILE_INVALID:
			return ca::errc::invalid_argument;
		case ERROR_FILENAME_EXCED_RANGE:
		case ERROR_INSUFFICIENT_BUFFER:
			return ca::errc::name_too_long;
		case ERROR_CANT_RESOLVE_FILENAME:
			return ca::errc::symlink_loop;
		case ERROR_DISK_FULL:
		case ERROR_HANDLE_DISK_FULL:
			return ca::errc::no_space;
		case ERROR_BROKEN_PIPE:
		case ERROR_NO_DATA:
		case ERROR_PIPE_NOT_CONNECTED:
			return ca::errc::broken_pipe;
		case ERROR_NOT_SUPPORTED:
		case ERROR_INVALID_FUNCTION:
		case ERROR_CALL_NOT_IMPLEMENTED:
			return ca::errc::not_supported;
		default:
			return ca::errc::io_error;
	}
}

[[nodiscard]] auto ca::sys::impl::windows_error(void) noexcept -> ca::error {

	const ca::error error = translated(::GetLastError());
	ca::sys::set_last_error(error);
	return error;
}

#endif
