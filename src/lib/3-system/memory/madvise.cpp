#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/memory/madvise.hpp"
#include "3-system/memory/page_size.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/impl/windows_error.hpp"

#	include <windows.h>
#else
#	include <sys/mman.h>
#endif


#if ca_platform(windows)

/* Decommitted and committed again, region by region: zeroed, as Linux gives them back. */
static auto dropped(ca::byte* at, ca::usz left) noexcept -> bool {

	while (left != 0U) {
		MEMORY_BASIC_INFORMATION region{};
		if (::VirtualQuery(at, &region, sizeof(region)) == 0U) [[unlikely]]
			return false;
		const ca::usz size = region.RegionSize < left ? region.RegionSize : left;
		if (region.State == MEM_COMMIT
			&& (::VirtualFree(at, size, MEM_DECOMMIT) == 0 || ::VirtualAlloc(at, size, MEM_COMMIT, region.Protect) == nullptr)) [[unlikely]]
			return false;
		  at += size;
		left -= size;
	}
	return true;
}

#else

static auto native(const ca::sys::advice advice) noexcept -> int {
	switch (advice) {
		case ca::sys::advice::random:
			return MADV_RANDOM;
		case ca::sys::advice::sequential:
			return MADV_SEQUENTIAL;
		case ca::sys::advice::will_need:
			return MADV_WILLNEED;
		case ca::sys::advice::dont_need:
			return MADV_DONTNEED;
		default:
			return MADV_NORMAL;
	}
}

#endif

[[nodiscard]] auto ca::sys::madvise(const ca::span<ca::byte> region, const ca::sys::advice advice) noexcept -> ca::result<void> {

#if ca_platform(windows)
	if (reinterpret_cast<ca::usz>(region.data()) % ca::sys::page_size() != 0U) [[unlikely]] {
		ca::sys::set_last_error(ca::errc::invalid_argument);
		return ca::failure{ca::errc::invalid_argument};
	}
	if (advice == ca::sys::advice::dont_need && !dropped(region.data(), region.size())) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return ca::result<void>{};
#elif ca_platform(linux) && ca_architecture(x86_64)
	const auto done = ca::syscall::madvise(region.data(), region.size(), native(advice));
	if (!done) [[unlikely]]
		return done.propagate();
	return ca::result<void>{};
#else
	if (::madvise(region.data(), region.size(), native(advice)) == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#endif
}
