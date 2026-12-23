#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "3-system/syscall/syscalls.hpp"
#include "3-system/time/resolution.hpp"

#if ca_platform(windows)
#	include <windows.h>
#else
#	include <time.h>
#endif


/* The clocks sys::now reads. */
#if ca_platform(macos)
static constexpr clockid_t MONOTONIC = CLOCK_UPTIME_RAW;
#elif ca_platform(linux)
static constexpr clockid_t MONOTONIC = CLOCK_MONOTONIC;
#endif


[[nodiscard]] auto ca::sys::resolution(const ca::sys::clock source) noexcept -> ca::i64 {

#if ca_platform(windows)
	if (source == ca::sys::clock::realtime)
		return 100;
	if (source == ca::sys::clock::monotonic) {
		LARGE_INTEGER frequency{};
		::QueryPerformanceFrequency(&frequency);
		return (1000000000 - 1) / frequency.QuadPart + 1;
	}
	DWORD adjustment = 0U;
	DWORD tick = 0U;
	BOOL disabled = 0;
	::GetSystemTimeAdjustment(&adjustment, &tick, &disabled);
	return static_cast<ca::i64>(tick) * 100;
#else
	const clockid_t id = source == ca::sys::clock::realtime ? CLOCK_REALTIME
		: source == ca::sys::clock::monotonic ? MONOTONIC
		: source == ca::sys::clock::process_cpu ? CLOCK_PROCESS_CPUTIME_ID : CLOCK_THREAD_CPUTIME_ID;
	timespec step{};
#	if ca_platform(linux) && ca_architecture(x86_64)
	static_cast<void>(ca::syscall::clock_getres(id, &step));
#	else
	::clock_getres(id, &step);
#	endif
	return static_cast<ca::i64>(step.tv_sec) * 1000000000 + static_cast<ca::i64>(step.tv_nsec);
#endif
}
