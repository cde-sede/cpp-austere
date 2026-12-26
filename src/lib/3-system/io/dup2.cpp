#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/io/dup2.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/file/impl/native_descriptor.hpp"
#	include "3-system/io/impl/pipe_end.hpp"

#	include <fcntl.h>
#	include <io.h>
#	include <windows.h>
#endif
#include <unistd.h>


#if ca_platform(windows)

/* Makes target, of the C runtime, another handle to the pipe end fd: its calls wait, whatever the
   end does. */
[[nodiscard]] static auto copy_native(const int fd, const int target) noexcept -> ca::result<void> {

	void* const pipe = ca::sys::impl::is_native(target) ? nullptr : ca::sys::impl::pipe_handle(fd);
	if (pipe == nullptr) [[unlikely]] {
		ca::sys::set_last_error(ca::errc::not_supported);
		return ca::failure{ca::errc::not_supported};
	}
	HANDLE copy = nullptr;
	if (::DuplicateHandle(::GetCurrentProcess(), pipe, ::GetCurrentProcess(), &copy, 0U, FALSE, DUPLICATE_SAME_ACCESS) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	const int opened = ::_open_osfhandle(reinterpret_cast<intptr_t>(copy), _O_BINARY | _O_NOINHERIT);
	if (opened == -1) [[unlikely]] {
		const ca::error error = ca::sys::impl::libc_error();
		::CloseHandle(copy);
		return ca::failure{error};
	}
	if (opened == target)
		return ca::result<void>{};
	ca::result<void> done{};
	if (::_dup2(opened, target) == -1) [[unlikely]]
		done = ca::failure{ca::sys::impl::libc_error()};
	::_close(opened);
	return done;
}

#endif


[[nodiscard]] auto ca::sys::dup2(const int fd, const int target) noexcept -> ca::result<void> {

#if ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::dup2(fd, target).transform([](ca::isz) {});
#else
#	if ca_platform(windows)
	if (ca::sys::impl::is_native(fd) || ca::sys::impl::is_native(target))
		return copy_native(fd, target);
#	endif
	if (::dup2(fd, target) == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#endif
}
