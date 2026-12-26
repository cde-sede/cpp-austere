#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/fsync.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/file/impl/handle_of.hpp"

#	include <windows.h>
#else
#	include <fcntl.h>
#	include <unistd.h>
#endif


/* macOS: fsync stops at the drive, whose cache only F_FULLFSYNC flushes; file systems without it
   get fsync. */
[[nodiscard]] auto ca::sys::fsync(const int fd) noexcept -> ca::result<void> {

#if ca_platform(windows)
	auto handle = ca::sys::impl::handle_of(fd);
	if (!handle) [[unlikely]]
		return handle.propagate();
	if (::FlushFileBuffers(*handle) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return ca::result<void>{};
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::fsync(fd).transform([](ca::isz) {});
#else
#	if ca_platform(macos)
	if (::fcntl(fd, F_FULLFSYNC) != -1)
		return ca::result<void>{};
#	endif
	if (::fsync(fd) == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#endif
}
