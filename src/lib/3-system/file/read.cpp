#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/read.hpp"
#include "3-system/syscall/restarting.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/errc.hpp"
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/file/impl/handle_of.hpp"
#	include "3-system/file/impl/native_descriptor.hpp"

#	include <windows.h>
#else
#	include <errno.h>
#	include <unistd.h>
#endif


[[nodiscard]] auto ca::sys::read(const int fd, const ca::span<ca::byte> buffer) noexcept -> ca::result<ca::usz> {

#if ca_platform(windows)
	if (ca::sys::impl::is_native(fd)) {
		const auto* const operations = ca::sys::impl::operations_of(fd);
		return operations != nullptr ? operations->_read(fd, buffer) : ca::result<ca::usz>{ca::failure{ca::errc::bad_descriptor}};
	}
	auto handle = ca::sys::impl::handle_of(fd);
	if (!handle) [[unlikely]]
		return handle.propagate();
	const DWORD wanted = buffer.size() < 0x7ffff000U ? static_cast<DWORD>(buffer.size()) : 0x7ffff000U;
	DWORD done = 0U;
	if (::ReadFile(*handle, buffer.data(), wanted, &done, nullptr) == 0 && ::GetLastError() != ERROR_BROKEN_PIPE) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return static_cast<ca::usz>(done);
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::restarting([&] {
		return ca::syscall::read(fd, buffer.data(), buffer.size());
	}).transform([](const ca::isz done) {
		return static_cast<ca::usz>(done);
	});
#else
	const ca::usz wanted = buffer.size() < 0x7ffff000U ? buffer.size() : 0x7ffff000U;
	ssize_t done{-1};
	do
		done = ::read(fd, buffer.data(), wanted);
	while (done == -1 && errno == EINTR);
	if (done == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return static_cast<ca::usz>(done);
#endif
}
