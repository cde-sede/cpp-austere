#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "3-system/io/isatty.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/file/impl/handle_of.hpp"

#	include <windows.h>
#else
#	include <sys/ioctl.h>
#	include <unistd.h>
#endif


[[nodiscard]] auto ca::sys::isatty(const int fd) noexcept -> bool {

#if ca_platform(windows)
	DWORD mode = 0U;
	auto handle = ca::sys::impl::handle_of(fd);
	return handle && ::GetConsoleMode(*handle, &mode) != 0;
#elif ca_platform(linux) && ca_architecture(x86_64)
	alignas(8) char settings[64];
	return static_cast<bool>(ca::syscall::ioctl(fd, TCGETS, settings));
#else
	return ::isatty(fd) == 1;
#endif
}
