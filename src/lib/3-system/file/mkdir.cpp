#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/mkdir.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/file/impl/wide_path.hpp"

#	include <windows.h>
#else
#	include <sys/stat.h>
#endif


[[nodiscard]] auto ca::sys::mkdir(const char* const path, const ca::u32 mode) noexcept -> ca::result<void> {

#if ca_platform(windows)
	static_cast<void>(mode);
	wchar_t wide[ca::sys::impl::WIDE_PATH_CAPACITY];
	auto converted = ca::sys::impl::wide_path(path, wide);
	if (!converted) [[unlikely]]
		return converted.propagate();
	if (::CreateDirectoryW(wide, nullptr) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return ca::result<void>{};
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::mkdir(path, mode).transform([](ca::isz) {});
#else
	if (::mkdir(path, static_cast<mode_t>(mode)) == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#endif
}
