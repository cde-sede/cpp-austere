#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/open.hpp"
#include "3-system/syscall/restarting.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/errc.hpp"
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/file/impl/wide_path.hpp"

#	include <stdint.h>
#	include <windows.h>
#	include <io.h>
#endif
#include <errno.h>
#include <fcntl.h>


#if ca_platform(windows)

/* Appending is an access right of the handle: every write then goes to the end, atomically. */
static auto access_of(const int flags) noexcept -> DWORD {

	const DWORD write = (flags & _O_APPEND) != 0 ? FILE_GENERIC_WRITE & ~static_cast<DWORD>(FILE_WRITE_DATA) : GENERIC_WRITE;
	switch (flags & (_O_WRONLY | _O_RDWR)) {
		case _O_RDONLY:
			return GENERIC_READ;
		case _O_WRONLY:
			return write;
		default:
			return GENERIC_READ | write;
	}
}

static auto disposition_of(const int flags) noexcept -> DWORD {

	if ((flags & _O_CREAT) != 0)
		return (flags & _O_EXCL) != 0 ? CREATE_NEW : OPEN_ALWAYS;
	return OPEN_EXISTING;
}

/* Through a handle of its own: the one open returns may only append. */
static auto truncated(const wchar_t* const path) noexcept -> bool {

	const HANDLE handle = ::CreateFileW(path, GENERIC_WRITE, FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, nullptr, TRUNCATE_EXISTING, 0U, nullptr);
	if (handle != INVALID_HANDLE_VALUE) [[likely]]
		return ::CloseHandle(handle) != 0;
	return false;
}

#endif

[[nodiscard]] auto ca::sys::open(const char* const path, const int flags, const ca::u32 mode) noexcept -> ca::result<int> {

#if ca_platform(windows)
	wchar_t wide[ca::sys::impl::WIDE_PATH_CAPACITY];
	auto converted = ca::sys::impl::wide_path(path, wide);
	if (!converted) [[unlikely]]
		return converted.propagate();
	SECURITY_ATTRIBUTES security{sizeof(SECURITY_ATTRIBUTES), nullptr, (flags & _O_NOINHERIT) == 0};
	const DWORD attributes = (mode & 0200U) != 0U || (flags & _O_CREAT) == 0 ? FILE_ATTRIBUTE_NORMAL : FILE_ATTRIBUTE_READONLY;
	const HANDLE handle = ::CreateFileW(wide, access_of(flags), FILE_SHARE_READ | FILE_SHARE_WRITE | FILE_SHARE_DELETE, &security, disposition_of(flags), attributes, nullptr);
	if (handle == INVALID_HANDLE_VALUE) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	const bool existed = (flags & _O_CREAT) == 0 || ::GetLastError() == ERROR_ALREADY_EXISTS;
	if ((flags & _O_TRUNC) != 0 && existed && !truncated(wide)) [[unlikely]] {
		const ca::error error = ca::sys::impl::windows_error();
		::CloseHandle(handle);
		return ca::failure{error};
	}
	const int fd = ::_open_osfhandle(reinterpret_cast<intptr_t>(handle), (flags & (_O_APPEND | _O_NOINHERIT)) | _O_BINARY);
	if (fd == -1) [[unlikely]] {
		::CloseHandle(handle);
		ca::sys::set_last_error(ca::errc::too_many_files);
		return ca::failure{ca::errc::too_many_files};
	}
	return fd;
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::restarting([&] {
		return ca::syscall::openat(AT_FDCWD, path, flags, mode);
	}).transform([](const ca::isz fd) {
		return static_cast<int>(fd);
	});
#else
	int fd{-1};
	do
		fd = ::open(path, flags, static_cast<mode_t>(mode));
	while (fd == -1 && errno == EINTR);
	if (fd == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return fd;
#endif
}
