#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/seek.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/errc.hpp"
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/file/impl/handle_of.hpp"

#	include <windows.h>
#endif
#include <unistd.h>


[[nodiscard]] auto ca::sys::seek(const int fd, const ca::i64 offset, const ca::sys::seek_origin origin) noexcept -> ca::result<ca::i64> {

	const int whence = origin == ca::sys::seek_origin::start ? SEEK_SET : origin == ca::sys::seek_origin::current ? SEEK_CUR : SEEK_END;
#if ca_platform(windows)
	static_assert(SEEK_SET == FILE_BEGIN && SEEK_CUR == FILE_CURRENT && SEEK_END == FILE_END);
	auto handle = ca::sys::impl::handle_of(fd);
	if (!handle) [[unlikely]]
		return handle.propagate();
	if (::GetFileType(*handle) != FILE_TYPE_DISK) [[unlikely]] {
		ca::sys::set_last_error(ca::errc::not_seekable);
		return ca::failure{ca::errc::not_seekable};
	}
	LARGE_INTEGER distance{};
	LARGE_INTEGER at{};
	distance.QuadPart = offset;
	if (::SetFilePointerEx(*handle, distance, &at, static_cast<DWORD>(whence)) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return static_cast<ca::i64>(at.QuadPart);
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::lseek(fd, offset, whence).transform([](const ca::isz at) {
		return static_cast<ca::i64>(at);
	});
#else
	const off_t at = ::lseek(fd, static_cast<off_t>(offset), whence);
	if (at == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return static_cast<ca::i64>(at);
#endif
}
