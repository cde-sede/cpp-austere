#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/net/send.hpp"
#include "3-system/syscall/restarting.hpp"
#include "3-system/syscall/syscalls.hpp"

#include <errno.h>
#include <sys/socket.h>


[[nodiscard]] auto ca::sys::send(const int fd, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

#if ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::restarting([&] {
		return ca::syscall::sendto(fd, bytes.data(), bytes.size(), MSG_NOSIGNAL, 0, 0);
	}).transform([](const ca::isz done) {
		return static_cast<ca::usz>(done);
	});
#else
	ssize_t done{-1};
	do
		done = ::send(fd, bytes.data(), bytes.size(), MSG_NOSIGNAL);
	while (done == -1 && errno == EINTR);
	if (done == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return static_cast<ca::usz>(done);
#endif
}
