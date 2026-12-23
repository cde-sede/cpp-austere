#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/rename.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/file/impl/wide_path.hpp"

#	include <windows.h>
#else
#	include <stdio.h>
#endif


[[nodiscard]] auto ca::sys::rename(const char* const from, const char* const to) noexcept -> ca::result<void> {

#if ca_platform(windows)
	wchar_t wide_from[ca::sys::impl::WIDE_PATH_CAPACITY];
	wchar_t wide_to[ca::sys::impl::WIDE_PATH_CAPACITY];
	auto converted = ca::sys::impl::wide_path(from, wide_from);
	if (converted)
		converted = ca::sys::impl::wide_path(to, wide_to);
	if (!converted) [[unlikely]]
		return converted.propagate();
	if (::MoveFileExW(wide_from, wide_to, MOVEFILE_REPLACE_EXISTING) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return ca::result<void>{};
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::rename(from, to).transform([](ca::isz) {});
#else
	if (::rename(from, to) == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#endif
}
