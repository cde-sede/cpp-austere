#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/memory/mprotect.hpp"
#include "3-system/memory/page_size.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/impl/windows_error.hpp"
#	include "3-system/memory/impl/page_protection.hpp"

#	include <windows.h>
#else
#	include <sys/mman.h>
#endif


[[nodiscard]] auto ca::sys::mprotect(const ca::span<ca::byte> region, const int protection) noexcept -> ca::result<void> {

#if ca_platform(windows)
	if (reinterpret_cast<ca::usz>(region.data()) % ca::sys::page_size() != 0U) [[unlikely]] {
		ca::sys::set_last_error(ca::errc::invalid_argument);
		return ca::failure{ca::errc::invalid_argument};
	}
	DWORD previous = 0U;
	if (::VirtualProtect(region.data(), region.size(), ca::sys::impl::page_protection(protection), &previous) == 0) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return ca::result<void>{};
#elif ca_platform(linux) && ca_architecture(x86_64)
	return ca::syscall::mprotect(region.data(), region.size(), protection).transform([](ca::isz) {});
#else
	if (::mprotect(region.data(), region.size(), protection) == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#endif
}
