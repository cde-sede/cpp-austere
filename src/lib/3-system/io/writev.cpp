#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/io/impl/bounded_buffers.hpp"
#include "3-system/io/writev.hpp"
#include "3-system/syscall/restarting.hpp"
#include "3-system/syscall/syscalls.hpp"

#include <errno.h>
#include <sys/types.h>
#include <sys/uio.h>


[[nodiscard]] auto ca::sys::writev(const int fd, const ca::span<const ca::sys::io_buffer> buffers) noexcept -> ca::result<ca::usz> {

	if (buffers.size() > 0x7FFFFFFFU) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
#if ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::restarting([&] {
		return ca::syscall::writev(fd, buffers.data(), buffers.size());
	}).transform([](const ca::isz done) {
		return static_cast<ca::usz>(done);
	});
#else
	ca::sys::io_buffer cut{ca::span<const ca::byte>{}};
	const ca::span<const ca::sys::io_buffer> bounded = ca::sys::impl::bounded_buffers(buffers, cut);
	ssize_t done{-1};
	do
		done = ::writev(fd, reinterpret_cast<const ::iovec*>(bounded.data()), static_cast<int>(bounded.size()));
	while (done == -1 && errno == EINTR);
	if (done == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return static_cast<ca::usz>(done);
#endif
}
