#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/access.hpp"
#include "3-system/file/access_checks.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/errc.hpp"
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/file/impl/wide_path.hpp"

#	include <windows.h>
#endif
#include <fcntl.h>
#include <unistd.h>


static_assert(ca::sys::access_checks::exists == F_OK);
static_assert(ca::sys::access_checks::execute == X_OK);
static_assert(ca::sys::access_checks::write == W_OK);
static_assert(ca::sys::access_checks::read == R_OK);

/* Windows: the read-only attribute decides writing, but not in a directory, where it means nothing;
   access control lists are not consulted. */
[[nodiscard]] auto ca::sys::access(const char* const path, const int checks) noexcept -> ca::result<void> {

#if ca_platform(windows)
	wchar_t wide[ca::sys::impl::WIDE_PATH_CAPACITY];
	auto converted = ca::sys::impl::wide_path(path, wide);
	if (!converted) [[unlikely]]
		return converted.propagate();
	const DWORD attributes = ::GetFileAttributesW(wide);
	if (attributes == INVALID_FILE_ATTRIBUTES) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	if ((checks & ca::sys::access_checks::write) != 0 && (attributes & (FILE_ATTRIBUTE_READONLY | FILE_ATTRIBUTE_DIRECTORY)) == FILE_ATTRIBUTE_READONLY) {
		ca::sys::set_last_error(ca::errc::access_denied);
		return ca::failure{ca::errc::access_denied};
	}
	return ca::result<void>{};
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::faccessat(AT_FDCWD, path, checks).transform([](ca::isz) {});
#else
	if (::access(path, checks) == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#endif
}
