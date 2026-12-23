#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/ftruncate.hpp"
#include "3-system/syscall/restarting.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/file/impl/handle_of.hpp"

#	include <windows.h>
#else
#	include <errno.h>
#	include <sys/types.h>
#	include <unistd.h>
#endif


[[nodiscard]] auto ca::sys::ftruncate(const int fd, const ca::u64 size) noexcept -> ca::result<void> {

#if ca_platform(windows)
	auto handle = ca::sys::impl::handle_of(fd);
	if (!handle) [[unlikely]]
		return handle.propagate();
	FILE_END_OF_FILE_INFO end{};
	end.EndOfFile.QuadPart = static_cast<LONGLONG>(size);
	if (::SetFileInformationByHandle(*handle, FileEndOfFileInfo, &end, sizeof(end)) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return ca::result<void>{};
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::restarting([fd, size] {
		return ca::syscall::ftruncate(fd, size);
	}).transform([](ca::isz) {});
#else
	int done{-1};
	do
		done = ::ftruncate(fd, static_cast<off_t>(size));
	while (done == -1 && errno == EINTR);
	if (done == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#endif
}
