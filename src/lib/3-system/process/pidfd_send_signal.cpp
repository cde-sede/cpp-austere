#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/process/pidfd_send_signal.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(linux) && !ca_architecture(x86_64)
#	include <sys/syscall.h>
#	include <unistd.h>
#endif


[[nodiscard]] auto ca::sys::pidfd_send_signal(const int pidfd, const int signal) noexcept -> ca::result<void> {

#if ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::pidfd_send_signal(pidfd, signal, nullptr, 0).transform([](ca::isz) {});
#elif ca_platform(linux)
	if (::syscall(SYS_pidfd_send_signal, pidfd, signal, nullptr, 0) == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#else
	static_cast<void>(pidfd);
	static_cast<void>(signal);
	return ca::failure{ca::errc::not_supported};
#endif
}
