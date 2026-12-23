#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/syscall/syscalls.hpp"
#include "3-system/time/now.hpp"
#include "3-system/time/sleep_for.hpp"

#if ca_platform(windows)
#	include <windows.h>
#else
#	include <errno.h>
#	include <time.h>
#endif


[[nodiscard]] auto ca::sys::sleep_for(const ca::i64 nanoseconds) noexcept -> ca::result<void> {

#if ca_platform(windows)
	if (nanoseconds < 0) [[unlikely]] {
		ca::sys::set_last_error(ca::errc::invalid_argument);
		return ca::failure{ca::errc::invalid_argument};
	}
	const ca::i64 start = ca::sys::now(ca::sys::clock::monotonic);
	for (ca::i64 left = nanoseconds; left > 0; left = nanoseconds - (ca::sys::now(ca::sys::clock::monotonic) - start)) {
		const ca::i64 milliseconds = (left - 1) / 1000000 + 1;
		::Sleep(milliseconds < INFINITE ? static_cast<DWORD>(milliseconds) : INFINITE - 1U);
	}
	return ca::result<void>{};
#else
	timespec left{static_cast<time_t>(nanoseconds / 1000000000), static_cast<long>(nanoseconds % 1000000000)};
#	if ca_platform(linux) && ca_architecture(x86_64)
	for (;;) {
		const auto slept = ca::syscall::nanosleep(&left, &left);
		if (slept || slept.error() != ca::errc::interrupted)
			return slept.transform([](ca::isz) {});
	}
#	else
	while (::nanosleep(&left, &left) == -1) {
		if (errno != EINTR) [[unlikely]]
			return ca::failure{ca::sys::impl::libc_error()};
	}
	return ca::result<void>{};
#	endif
#endif
}
