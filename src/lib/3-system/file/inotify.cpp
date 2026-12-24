#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/i32.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/last_error.hpp"
#include "3-system/file/file_events.hpp"
#include "3-system/file/inotify_add.hpp"
#include "3-system/file/inotify_init.hpp"
#include "3-system/file/inotify_read.hpp"
#include "3-system/file/inotify_remove.hpp"
#include "3-system/file/read.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/syscall/syscalls.hpp"

#if ca_platform(linux)
#	include <fcntl.h>
#	include <limits.h>
#	include <stddef.h>
#	include <sys/inotify.h>
static_assert(IN_NONBLOCK == O_NONBLOCK && IN_CLOEXEC == O_CLOEXEC);
static_assert(ca::sys::file_events::accessed == IN_ACCESS);
static_assert(ca::sys::file_events::modified == IN_MODIFY);
static_assert(ca::sys::file_events::attributes == IN_ATTRIB);
static_assert(ca::sys::file_events::closed_written == IN_CLOSE_WRITE);
static_assert(ca::sys::file_events::closed_unwritten == IN_CLOSE_NOWRITE);
static_assert(ca::sys::file_events::opened == IN_OPEN);
static_assert(ca::sys::file_events::moved_from == IN_MOVED_FROM);
static_assert(ca::sys::file_events::moved_to == IN_MOVED_TO);
static_assert(ca::sys::file_events::created == IN_CREATE);
static_assert(ca::sys::file_events::deleted == IN_DELETE);
static_assert(ca::sys::file_events::deleted_self == IN_DELETE_SELF);
static_assert(ca::sys::file_events::moved_self == IN_MOVE_SELF);
static_assert(ca::sys::file_events::unmounted == IN_UNMOUNT);
static_assert(ca::sys::file_events::overflowed == IN_Q_OVERFLOW);
static_assert(ca::sys::file_events::ignored == IN_IGNORED);
static_assert(ca::sys::file_events::directory == IN_ISDIR);
static_assert(ca::sys::file_events::only_directory == IN_ONLYDIR);
static_assert(ca::sys::file_events::no_follow == IN_DONT_FOLLOW);
static_assert(ca::sys::file_events::skip_unlinked == IN_EXCL_UNLINK);
static_assert(ca::sys::file_events::add == IN_MASK_ADD);
static_assert(ca::sys::file_events::once == IN_ONESHOT);
#endif


namespace {

	/* @DOC struct inotify_event before its name. */
	struct event_header final {
			using self = event_header;
			ca::i32 _watch;
			ca::u32 _events;
			ca::u32 _cookie;
			ca::u32 _length;
	}; // struct event_header

#if ca_platform(linux)
	static_assert(sizeof(event_header) == sizeof(::inotify_event) && offsetof(::inotify_event, name) == sizeof(event_header));
	static_assert(offsetof(event_header, _watch) == offsetof(::inotify_event, wd) && offsetof(event_header, _events) == offsetof(::inotify_event, mask));
	static_assert(offsetof(event_header, _cookie) == offsetof(::inotify_event, cookie) && offsetof(event_header, _length) == offsetof(::inotify_event, len));
	static_assert(ca::sys::inotify_minimum_buffer == sizeof(event_header) + NAME_MAX + 1U);
#endif

} // namespace

[[nodiscard]] auto ca::sys::inotify_init(const int flags) noexcept -> ca::result<int> {

	if ((flags & ~(ca::fs::impl::CLOEXEC | ca::fs::impl::NONBLOCK)) != 0) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
#if ca_platform(linux) && ca_architecture(x86_64)
	const auto made = ca::syscall::inotify_init1(flags);
	if (!made) [[unlikely]]
		return made.propagate();
	return static_cast<int>(*made);
#elif ca_platform(linux)
	const int fd = ::inotify_init1(flags);
	if (fd == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return fd;
#else
	return ca::failure{ca::errc::not_supported};
#endif
}

[[nodiscard]] auto ca::sys::inotify_add(const int fd, const char* const path, const ca::u32 events) noexcept -> ca::result<int> {

#if ca_platform(linux) && ca_architecture(x86_64)
	const auto added = ca::syscall::inotify_add_watch(fd, path, events);
	if (!added) [[unlikely]]
		return added.propagate();
	return static_cast<int>(*added);
#elif ca_platform(linux)
	const int watch = ::inotify_add_watch(fd, path, events);
	if (watch == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return watch;
#else
	static_cast<void>(fd);
	static_cast<void>(path);
	static_cast<void>(events);
	return ca::failure{ca::errc::not_supported};
#endif
}

[[nodiscard]] auto ca::sys::inotify_remove(const int fd, const int watch) noexcept -> ca::result<void> {

#if ca_platform(linux) && ca_architecture(x86_64)
	const auto removed = ca::syscall::inotify_rm_watch(fd, watch);
	if (!removed) [[unlikely]]
		return removed.propagate();
	return ca::result<void>{};
#elif ca_platform(linux)
	if (::inotify_rm_watch(fd, watch) == -1) [[unlikely]]
		return ca::failure{ca::sys::impl::libc_error()};
	return ca::result<void>{};
#else
	static_cast<void>(fd);
	static_cast<void>(watch);
	return ca::failure{ca::errc::not_supported};
#endif
}

[[nodiscard]] auto ca::sys::inotify_read(const int fd, const ca::span<ca::byte> buffer) noexcept -> ca::result<ca::sys::inotify_events> {

	if (buffer.size() < ca::sys::inotify_minimum_buffer) [[unlikely]]
		return ca::failure{ca::errc::invalid_argument};
	const auto size = ca::sys::read(fd, buffer);
	if (!size) [[unlikely]]
		return size.propagate();
	return ca::sys::inotify_events{ca::span<const ca::byte>{buffer.data(), *size}};
}

[[nodiscard]] auto ca::sys::inotify_events::next(void) noexcept -> ca::optional<ca::sys::inotify_event> {

	event_header header;
	if (_bytes.size() < sizeof(header)) {
		_bytes = ca::span<const ca::byte>{};
		return ca::nullopt;
	}
	ca::copy_bytes(&header, _bytes.data(), sizeof(header));
	const ca::usz room = _bytes.size() - sizeof(header);
	if (header._length > room) [[unlikely]] {
		_bytes = ca::span<const ca::byte>{};
		return ca::nullopt;
	}
	const char* const name = reinterpret_cast<const char*>(_bytes.data() + sizeof(header));
	ca::usz length = 0U;
	while (length < header._length && name[length] != '\0')
		++length;
	_bytes = ca::span<const ca::byte>{_bytes.data() + sizeof(header) + header._length, room - header._length};
	return ca::sys::inotify_event{header._watch, header._events, header._cookie, ca::sv::str{name, length}};
}
