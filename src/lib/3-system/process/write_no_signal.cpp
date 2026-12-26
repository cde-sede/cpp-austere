#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/write.hpp"
#include "3-system/process/impl/native_signal_set.hpp"
#include "3-system/process/mask_change.hpp"
#include "3-system/process/signal_set.hpp"
#include "3-system/process/signals.hpp"
#include "3-system/process/sigprocmask.hpp"
#include "3-system/process/write_no_signal.hpp"
#include "3-system/syscall/syscalls.hpp"

#include <signal.h>

#if ca_platform(windows)

[[nodiscard]] auto ca::sys::write_no_signal(const int fd, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {
	return ca::sys::write(fd, bytes);
}

#else

static auto is_pending(void) noexcept -> bool {

	sigset_t pending{};
#if ca_platform(linux) && ca_architecture(x86_64)
	if (!ca::syscall::rt_sigpending(&pending, 8)) [[unlikely]]
		return false;
#else
	if (::sigpending(&pending) == -1) [[unlikely]]
		return false;
#endif
	return ca::sys::impl::from_native(&pending).contains(ca::sys::signals::pipe);
}

/* Takes the pending SIGPIPE. None is pending when the process ignores the signal. */
static auto take(const ca::sys::signal_set& set) noexcept -> void {

	sigset_t wanted{};
	ca::sys::impl::to_native(set, &wanted);
#if ca_platform(linux) && ca_architecture(x86_64)
	const timespec now{};
	static_cast<void>(ca::syscall::rt_sigtimedwait(&wanted, nullptr, &now, 8));
#else
	int taken{0};
	if (is_pending())
		static_cast<void>(::sigwait(&wanted, &taken));
#endif
}

[[nodiscard]] auto ca::sys::write_no_signal(const int fd, const ca::span<const ca::byte> bytes) noexcept -> ca::result<ca::usz> {

	ca::sys::signal_set set;
	set.add(ca::sys::signals::pipe);
	const auto previous = ca::sys::sigprocmask(ca::sys::mask_change::block, set);
	if (!previous) [[unlikely]]
		return previous.propagate();
	const bool was_blocked = previous->contains(ca::sys::signals::pipe);
	const bool keeps = was_blocked && is_pending();
	auto written = ca::sys::write(fd, bytes);
	if (!written && written.error() == ca::errc::broken_pipe && !keeps)
		take(set);
	if (!was_blocked) {
		const auto restored = ca::sys::sigprocmask(ca::sys::mask_change::unblock, set);
		if (!restored) [[unlikely]]
			return restored.propagate();
	}
	return written;
}

#endif
