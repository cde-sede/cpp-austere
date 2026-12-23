#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/rmdir.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/file/impl/wide_path.hpp"

#	include <windows.h>
#else
#	include <unistd.h>
#endif


[[nodiscard]] auto ca::sys::rmdir(const char* const path) noexcept -> ca::result<void> {

#if ca_platform(windows)
	wchar_t wide[ca::sys::impl::WIDE_PATH_CAPACITY];
	auto converted = ca::sys::impl::wide_path(path, wide);
	if (!converted) [[unlikely]]
		return converted.propagate();
	if (::RemoveDirectoryW(wide) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return ca::result<void>{};
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::rmdir(path).transform([](ca::isz) {});
#else
	if (::rmdir(path) == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#endif
}
