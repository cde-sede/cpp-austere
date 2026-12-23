#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/memory/munmap.hpp"
#include "3-system/memory/page_size.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(windows)
#	include "3-system/error/errc.hpp"
#	include "3-system/error/impl/windows_error.hpp"

#	include <windows.h>
#else
#	include <sys/mman.h>
#endif


#if ca_platform(windows)

static SRWLOCK partial_unmapping = SRWLOCK_INIT; // file-state: ignore

/* The start of the VirtualAlloc block address is in, null when it is in none. */
static auto block_of(const void* const address) noexcept -> ca::byte* {

	MEMORY_BASIC_INFORMATION region{};
	if (::VirtualQuery(address, &region, sizeof(region)) == 0U || region.State == MEM_FREE)
		return nullptr;
	return static_cast<ca::byte*>(region.AllocationBase);
}

static auto has_pages(const ca::byte* const block) noexcept -> bool {

	MEMORY_BASIC_INFORMATION region{};
	for (const ca::byte* at = block; ::VirtualQuery(at, &region, sizeof(region)) != 0U; at += region.RegionSize) {
		if (region.State == MEM_FREE || region.AllocationBase != block)
			return false;
		if (region.State == MEM_COMMIT)
			return true;
	}
	return false;
}

/* Windows only releases whole blocks: a part is decommitted, and the block released with its last
   part. Under the lock, so exactly one of the threads unmapping parts of a block sees it empty. */
static auto unmap_part(const ca::span<ca::byte> part, ca::byte* const block) noexcept -> bool {

	::AcquireSRWLockExclusive(&partial_unmapping);
	bool done = ::VirtualFree(part.data(), part.size(), MEM_DECOMMIT) != 0;
	if (done && !has_pages(block))
		done = ::VirtualFree(block, 0U, MEM_RELEASE) != 0;
	::ReleaseSRWLockExclusive(&partial_unmapping);
	return done;
}

#endif

[[nodiscard]] auto ca::sys::munmap(const ca::span<ca::byte> mapping) noexcept -> ca::result<void> {

#if ca_platform(windows)
	ca::byte* const block = block_of(mapping.data());
	if (block == nullptr || mapping.size() == 0U || reinterpret_cast<ca::usz>(mapping.data()) % ca::sys::page_size() != 0U) [[unlikely]] {
		ca::sys::set_last_error(ca::errc::invalid_argument);
		return ca::failure{ca::errc::invalid_argument};
	}
	const bool whole = block == mapping.data() && block_of(block + mapping.size()) != block;
	if (whole ? ::VirtualFree(block, 0U, MEM_RELEASE) == 0 : !unmap_part(mapping, block)) [[unlikely]]
		return ca::failure{ca::sys::impl::windows_error()};
	return ca::result<void>{};
#elif ca_platform(linux) && ca_architecture(x86_64)
	const auto done = ca::syscall::munmap(mapping.data(), mapping.size());
	if (!done) [[unlikely]]
		return done.propagate();
	return ca::result<void>{};
#else
	if (::munmap(mapping.data(), mapping.size()) == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#endif
}
