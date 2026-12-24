#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/dup_from.hpp"
#include "3-system/syscall/syscalls.hpp"

#include <fcntl.h>


[[nodiscard]] auto ca::sys::dup_from(const int fd, const int minimum, const bool cloexec) noexcept -> ca::result<int> {

	const int command = cloexec ? F_DUPFD_CLOEXEC : F_DUPFD;
#if ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::fcntl(fd, command, minimum).transform([](const ca::isz copy) {
		return static_cast<int>(copy);
	});
#else
	const int copy = ::fcntl(fd, command, minimum);
	if (copy == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return copy;
#endif
}
