#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "3-system/syscall/syscalls.hpp"
#include "3-system/thread/futex_wait.hpp"
#include "3-system/thread/impl/ulock.hpp"

#if ca_platform(linux)
#	include <linux/futex.h>
#	include <sys/syscall.h>
#elif ca_platform(windows)
#	include <windows.h>
#endif


static auto wait_on(ca::u32* const address, const ca::u32 expected) noexcept -> void {

#if ca_platform(windows)
	ca::u32 compared = expected;
	::WaitOnAddress(address, &compared, sizeof(compared), INFINITE);
#elif ca_platform(linux)
#	if ca_architecture(x86_64)
	static_cast<void>(ca::syscall::futex(address, FUTEX_WAIT_PRIVATE, expected, nullptr, nullptr, 0));
#	else
	static_cast<void>(ca::syscall::invoke(SYS_futex, address, FUTEX_WAIT_PRIVATE, expected, nullptr, nullptr, 0));
#	endif
#else
	static_cast<void>(::__ulock_wait(ca::sys::impl::ulock_compare_and_wait | ca::sys::impl::ulock_no_errno, address, expected, 0U));
#endif
}

auto ca::sys::futex_wait(const ca::atomic<ca::u32>& word, const ca::u32 expected) noexcept -> void {
	wait_on(const_cast<ca::u32*>(reinterpret_cast<const ca::u32*>(&word)), expected);
}

auto ca::sys::futex_wait(const ca::atomic_ref<ca::u32> word, const ca::u32 expected) noexcept -> void {
	wait_on(word.address(), expected);
}
