#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/memory/mremap.hpp"
#include "3-system/memory/munmap.hpp"
#include "3-system/memory/page_size.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(linux)
#	include <sys/mman.h>
#endif


[[nodiscard]] auto ca::sys::mremap(const ca::span<ca::byte> mapping, const ca::usz size, const ca::sys::remapping remapping) noexcept -> ca::result<ca::span<ca::byte>> {

#if ca_platform(linux)
	const int flags = remapping == ca::sys::remapping::may_move ? MREMAP_MAYMOVE : 0;
#	if ca_architecture(x86_64)
	return ca::syscall::mremap(mapping.data(), mapping.size(), size, flags, nullptr).transform([size](const ca::isz address) {
		return ca::span<ca::byte>{reinterpret_cast<ca::byte*>(address), size};
	});
#	else
	void* const moved = ::mremap(mapping.data(), mapping.size(), size, flags);
	if (moved == MAP_FAILED) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::span<ca::byte>{static_cast<ca::byte*>(moved), size};
#	endif
#elif ca_platform(windows)
	static_cast<void>(remapping);
	const ca::usz page = ca::sys::page_size();
	const ca::usz kept = size + (page - size % page) % page;
	if (size == 0U || size > mapping.size()) [[unlikely]]
		return ca::failure{size == 0U ? ca::errc::invalid_argument : ca::errc::not_supported};
	if (kept < mapping.size()) {
		auto unmapped = ca::sys::munmap(ca::span<ca::byte>{mapping.data() + kept, mapping.size() - kept});
		if (!unmapped) [[unlikely]]
			return unmapped.propagate();
	}
	return ca::span<ca::byte>{mapping.data(), size};
#else
	static_cast<void>(mapping);
	static_cast<void>(size);
	static_cast<void>(remapping);
	return ca::failure{ca::errc::not_supported};
#endif
}
