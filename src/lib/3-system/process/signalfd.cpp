#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/i32.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/process/impl/native_signal_set.hpp"
#include "3-system/process/signalfd.hpp"
#include "3-system/process/signalfd_change.hpp"
#include "3-system/process/signalfd_read.hpp"
#include "3-system/syscall/restarting.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(linux)
#	include <errno.h>
#	include <fcntl.h>
#	include <signal.h>
#	include <sys/signalfd.h>
#	include <unistd.h>
static_assert(SFD_NONBLOCK == O_NONBLOCK && SFD_CLOEXEC == O_CLOEXEC);
static_assert(sizeof(signalfd_siginfo) == 128U);
static_assert(sizeof(signalfd_siginfo::ssi_signo) == sizeof(ca::u32) && sizeof(signalfd_siginfo::ssi_code) == sizeof(ca::i32));
static_assert(sizeof(signalfd_siginfo::ssi_pid) == sizeof(ca::i32) && sizeof(signalfd_siginfo::ssi_uid) == sizeof(ca::u32));
static_assert(sizeof(signalfd_siginfo::ssi_ptr) == sizeof(ca::u64));


[[nodiscard]] static auto apply(const int fd, const ca::sys::signal_set& set, const int flags) noexcept -> ca::result<int> {

	sigset_t wanted{};
	ca::sys::impl::to_native(set, &wanted);
#	if ca_architecture(x86_64)
	const auto made = ca::syscall::signalfd4(fd, &wanted, 8, flags);
	if (!made) [[unlikely]]
		return made.propagate();
	return static_cast<int>(*made);
#	else
	const int made = ::signalfd(fd, &wanted, flags);
	if (made == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return made;
#	endif
}

#endif

[[nodiscard]] auto ca::sys::signalfd(const ca::sys::signal_set& set, const int flags) noexcept -> ca::result<int> {

	if ((flags & ~(ca::fs::impl::CLOEXEC | ca::fs::impl::NONBLOCK)) != 0) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
#if ca_platform(linux)
	return apply(-1, set, flags);
#else
	static_cast<void>(set);
	return ca::failure{ca::errc::not_supported};
#endif
}

[[nodiscard]] auto ca::sys::signalfd_change(const int fd, const ca::sys::signal_set& set) noexcept -> ca::result<void> {

#if ca_platform(linux)
	if (fd < 0) [[unlikely]]
		return ca::failure{ca::errc::bad_descriptor};
	const auto changed = apply(fd, set, 0);
	if (!changed) [[unlikely]]
		return changed.propagate();
	return ca::result<void>{};
#else
	static_cast<void>(fd);
	static_cast<void>(set);
	return ca::failure{ca::errc::not_supported};
#endif
}

[[nodiscard]] auto ca::sys::signalfd_read(const int fd) noexcept -> ca::result<ca::sys::signal_info> {

#if ca_platform(linux)
	signalfd_siginfo info{};
#	if ca_architecture(x86_64)
	const auto done = ca::syscall::restarting([&] {
		return ca::syscall::read(fd, &info, sizeof(info));
	});
	if (!done) [[unlikely]]
		return done.propagate();
	const ca::usz size = static_cast<ca::usz>(*done);
#	else
	ssize_t done{-1};
	do
		done = ::read(fd, &info, sizeof(info));
	while (done == -1 && errno == EINTR);
	if (done == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	const ca::usz size = static_cast<ca::usz>(done);
#	endif
	if (size != sizeof(info)) [[unlikely]]
		return ca::failure{ca::errc::io_error};
	return ca::sys::signal_info{static_cast<int>(info.ssi_signo), info.ssi_code, static_cast<ca::i32>(info.ssi_pid), info.ssi_uid, static_cast<ca::i64>(info.ssi_ptr)};
#else
	static_cast<void>(fd);
	return ca::failure{ca::errc::not_supported};
#endif
}
