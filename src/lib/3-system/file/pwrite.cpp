#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/pwrite.hpp"
#include "3-system/syscall/restarting.hpp"
#include "3-system/syscall/syscalls.hpp"

#include <errno.h>
#include <sys/types.h>
#include <unistd.h>


[[nodiscard]] auto ca::sys::pwrite(const int fd, const ca::span<const ca::byte> bytes, const ca::u64 offset) noexcept -> ca::result<ca::usz> {

#if ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::restarting([&] {
		return ca::syscall::pwrite64(fd, bytes.data(), bytes.size(), offset);
	}).transform([](const ca::isz done) {
		return static_cast<ca::usz>(done);
	});
#else
	const ca::usz wanted = bytes.size() < 0x7ffff000U ? bytes.size() : 0x7ffff000U;
	ssize_t done{-1};
	do
		done = ::pwrite(fd, bytes.data(), wanted, static_cast<off_t>(offset));
	while (done == -1 && errno == EINTR);
	if (done == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return static_cast<ca::usz>(done);
#endif
}
