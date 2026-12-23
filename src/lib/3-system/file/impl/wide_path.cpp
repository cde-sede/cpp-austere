#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/impl/windows_error.hpp"
#include "3-system/file/impl/wide_path.hpp"

#if ca_platform(windows)

#include <windows.h>


[[nodiscard]] auto ca::sys::impl::wide_path(const char* const path, wchar_t (&into)[WIDE_PATH_CAPACITY]) noexcept -> ca::result<void> {

	if (::MultiByteToWideChar(CP_UTF8, MB_ERR_INVALID_CHARS, path, -1, into, static_cast<int>(WIDE_PATH_CAPACITY)) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return ca::result<void>{};
}

#endif
