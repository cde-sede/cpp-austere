#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/fcntl.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/errc.hpp"
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/file/impl/handle_of.hpp"
#	include "3-system/file/impl/native_descriptor.hpp"
#	include "3-system/fs/options.hpp"

#	include <windows.h>
#else
#	include <fcntl.h>
#endif


#if ca_platform(windows)

/* A descriptor of the C runtime: cloexec is that children do not inherit its handle. Its status
   flags cannot be told, nor changed. */
[[nodiscard]] static auto control_file(const int fd, const int command, const int argument) noexcept -> ca::result<int> {

	const auto handle = ca::sys::impl::handle_of(fd);
	if (!handle) [[unlikely]]
		return handle.propagate();
	DWORD flags = 0U;
	switch (command) {
		case ca::fs::descriptor_flags::GET:
			if (::GetHandleInformation(*handle, &flags) == 0) [[unlikely]]
				return ca::failure{ca::sys::impl::windows_error()};
			return (flags & HANDLE_FLAG_INHERIT) != 0U ? 0 : ca::fs::cloexec_t::VALUE;
		case ca::fs::descriptor_flags::SET:
			if ((argument & ~ca::fs::cloexec_t::VALUE) != 0) [[unlikely]]
				return ca::failure{ca::errc::not_supported};
			if (::SetHandleInformation(*handle, HANDLE_FLAG_INHERIT, argument == 0 ? HANDLE_FLAG_INHERIT : 0U) == 0) [[unlikely]]
				return ca::failure{ca::sys::impl::windows_error()};
			return 0;
		default:
			return ca::failure{ca::errc::not_supported};
	}
}

/* Of the four commands, what a descriptor can have here: cloexec, which every native descriptor
   has (a child is given its three streams and nothing else), and nonblock. */
[[nodiscard]] static auto control(const int fd, const int command, const int argument) noexcept -> ca::result<int> {

	if (!ca::sys::impl::is_native(fd))
		return control_file(fd, command, argument);
	const auto* const operations = ca::sys::impl::operations_of(fd);
	if (operations == nullptr) [[unlikely]]
		return ca::failure{ca::errc::bad_descriptor};
	const auto nonblocking = operations->_is_nonblocking(fd);
	if (!nonblocking) [[unlikely]]
		return nonblocking.propagate();
	switch (command) {
		case ca::fs::descriptor_flags::GET:
			return ca::fs::cloexec_t::VALUE;
		case ca::fs::descriptor_flags::SET:
			if (argument != ca::fs::cloexec_t::VALUE) [[unlikely]]
				return ca::failure{ca::errc::not_supported};
			return 0;
		case ca::fs::status_flags::GET:
			return *nonblocking ? ca::fs::nonblock_t::VALUE : 0;
		case ca::fs::status_flags::SET:
			if ((argument & ~ca::fs::nonblock_t::VALUE) != 0) [[unlikely]]
				return ca::failure{ca::errc::not_supported};
			return operations->_set_nonblocking(fd, argument != 0).transform([] { return 0; });
		default:
			return ca::failure{ca::errc::invalid_argument};
	}
}

#endif

[[nodiscard]] auto ca::sys::fcntl(const int fd, const int command) noexcept -> ca::result<int> {

#if ca_platform(windows)
	return control(fd, command, 0);
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::fcntl(fd, command, 0).transform([](const ca::isz value) {
		return static_cast<int>(value);
	});
#else
	const int value = ::fcntl(fd, command);
	if (value == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return value;
#endif
}

[[nodiscard]] auto ca::sys::fcntl(const int fd, const int command, const int argument) noexcept -> ca::result<int> {

#if ca_platform(windows)
	return control(fd, command, argument);
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::fcntl(fd, command, argument).transform([](const ca::isz value) {
		return static_cast<int>(value);
	});
#else
	const int value = ::fcntl(fd, command, argument);
	if (value == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return value;
#endif
}
