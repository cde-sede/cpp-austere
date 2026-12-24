#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/process/pidfd_open.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(linux) && !ca_architecture(x86_64)
#	include <sys/syscall.h>
#	include <unistd.h>
#endif


[[nodiscard]] auto ca::sys::pidfd_open(const ca::i32 pid) noexcept -> ca::result<int> {

#if ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::pidfd_open(pid, 0).transform([](const ca::isz fd) {
		return static_cast<int>(fd);
	});
#elif ca_platform(linux)
	const long fd = ::syscall(SYS_pidfd_open, pid, 0);
	if (fd == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return static_cast<int>(fd);
#else
	static_cast<void>(pid);
	return ca::failure{ca::errc::not_supported};
#endif
}
