#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/dup_from.hpp"
#include "3-system/syscall/syscalls.hpp"

#include <fcntl.h>
#if ca_platform(windows)
#	include <io.h>

/* The lowest copies are kept until one is high enough, then closed. No child inherits any but its
   standard streams. */
[[nodiscard]] static auto copy_above(const int fd, const int minimum) noexcept -> ca::result<int> {

	const int copy = ::_dup(fd);
	if (copy == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	if (copy >= minimum)
		return copy;
	const auto higher = copy_above(fd, minimum);
	::_close(copy);
	return higher;
}
#endif


[[nodiscard]] auto ca::sys::dup_from(const int fd, const int minimum, const bool cloexec) noexcept -> ca::result<int> {

#if ca_platform(windows)
	static_cast<void>(cloexec);
	return copy_above(fd, minimum);
#elif ca_platform(linux) && ca_architecture(x86_64)
	const int command = cloexec ? F_DUPFD_CLOEXEC : F_DUPFD;
	return ca::syscall::fcntl(fd, command, minimum).transform([](const ca::isz copy) {
		return static_cast<int>(copy);
	});
#else
	const int command = cloexec ? F_DUPFD_CLOEXEC : F_DUPFD;
	const int copy = ::fcntl(fd, command, minimum);
	if (copy == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return copy;
#endif
}
