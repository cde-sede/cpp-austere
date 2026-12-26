#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/syscall/syscalls.hpp"
#include "3-system/thread/futex_wait_until.hpp"
#include "3-system/thread/impl/ulock.hpp"
#include "3-system/time/now.hpp"

#if ca_platform(linux)
#	include <linux/futex.h>
#	include <sys/syscall.h>
#	include <time.h>
#elif ca_platform(windows)
#	include <windows.h>
#endif


[[nodiscard]] auto ca::sys::futex_wait_until(const ca::atomic<ca::u32>& word, const ca::u32 expected, const ca::i64 deadline) noexcept -> ca::result<void> {

#if ca_platform(linux)
	const ca::i64 at = deadline > 0 ? deadline : 0;
	const timespec until{static_cast<time_t>(at / 1000000000), static_cast<long>(at % 1000000000)};
	ca::u32* const address = const_cast<ca::u32*>(reinterpret_cast<const ca::u32*>(&word));
#	if ca_architecture(x86_64)
	const auto waited = ca::syscall::futex(address, FUTEX_WAIT_BITSET_PRIVATE, expected, &until, nullptr, FUTEX_BITSET_MATCH_ANY);
#	else
	const auto waited = ca::syscall::invoke(SYS_futex, address, FUTEX_WAIT_BITSET_PRIVATE, expected, &until, nullptr, FUTEX_BITSET_MATCH_ANY);
#	endif
	if (!waited && waited.error() == ca::errc::timed_out) [[unlikely]]
		return ca::failure{ca::errc::timed_out};
	return ca::result<void>{};
#elif ca_platform(windows)
	const ca::i64 left = deadline - ca::sys::now(ca::sys::clock::monotonic);
	if (left <= 0) [[unlikely]]
		return ca::failure{ca::errc::timed_out};
	const ca::i64 milliseconds = (left - 1) / 1000000 + 1;
	ca::u32 compared = expected;
	void* const address = const_cast<ca::atomic<ca::u32>*>(&word);
	const bool woken = ::WaitOnAddress(address, &compared, sizeof(compared), milliseconds < INFINITE ? static_cast<DWORD>(milliseconds) : INFINITE - 1U) != 0;
	if (!woken && ca::sys::now(ca::sys::clock::monotonic) >= deadline)
		return ca::failure{ca::errc::timed_out};
	return ca::result<void>{};
#else
	const ca::i64 left = deadline - ca::sys::now(ca::sys::clock::monotonic);
	if (left <= 0) [[unlikely]]
		return ca::failure{ca::errc::timed_out};
	const ca::i64 microseconds = (left - 1) / 1000 + 1;
	const ca::u32 timeout = microseconds < 0xFFFFFFFF ? static_cast<ca::u32>(microseconds) : 0xFFFFFFFFU;
	void* const address = const_cast<ca::atomic<ca::u32>*>(&word);
	const int woken = ::__ulock_wait(ca::sys::impl::ulock_compare_and_wait | ca::sys::impl::ulock_no_errno, address, expected, timeout);
	if (woken < 0 && ca::sys::now(ca::sys::clock::monotonic) >= deadline)
		return ca::failure{ca::errc::timed_out};
	return ca::result<void>{};
#endif
}
