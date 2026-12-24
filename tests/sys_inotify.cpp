// expect: exit 0
// link: both
// ca::sys::inotify_*: created, written, renamed (one cookie) and deleted entries with their
// names, the event of a file itself without one, ignored after remove, errors; inotify_events
// over cut bytes stops inside them.
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/chdir.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/file_events.hpp"
#include "3-system/file/inotify_add.hpp"
#include "3-system/file/inotify_init.hpp"
#include "3-system/file/inotify_read.hpp"
#include "3-system/file/inotify_remove.hpp"
#include "3-system/file/mkdtemp.hpp"
#include "3-system/file/open.hpp"
#include "3-system/file/rename.hpp"
#include "3-system/file/rmdir.hpp"
#include "3-system/file/unlink.hpp"
#include "3-system/file/write_all.hpp"
#include "3-system/fs/options.hpp"

namespace events = ca::sys::file_events;

namespace {

	auto check(char* const dir) noexcept -> int {

		const auto fd = ca::sys::inotify_init(ca::fs::cloexec_t::OPEN_VALUE | ca::fs::nonblock_t::OPEN_VALUE);
		if (!fd)
			return 2;
		ca::byte buffer[4096];
		const auto none = ca::sys::inotify_read(*fd, buffer);
		if (none || none.error() != ca::errc::try_again)
			return 3;
		const ca::u32 wanted = events::created | events::closed_written | events::moved_from | events::moved_to | events::deleted | events::only_directory;
		const auto watch = ca::sys::inotify_add(*fd, dir, wanted);
		if (!watch)
			return 4;

		if (!ca::sys::chdir(dir))
			return 5;
		const auto file = ca::sys::open("one", ca::fs::access::WRITE_ONLY | ca::fs::create_t::OPEN_VALUE, 0600U);
		if (!file || !ca::sys::write_all(*file, ca::sv::str{"x"}) || !ca::sys::close(*file) || !ca::sys::rename("one", "a longer name") || !ca::sys::unlink("a longer name"))
			return 6;
		auto got = ca::sys::inotify_read(*fd, buffer);
		if (!got)
			return 7;
		const ca::usz size = got->left();
		const ca::u32 expected[] = {events::created, events::closed_written, events::moved_from, events::moved_to, events::deleted};
		ca::u32 cookie = 0U;
		for (ca::usz i = 0U; i < 5U; ++i) {
			const auto event = got->next();
			if (!event || !event->has(expected[i]) || event->watch() != *watch)
				return 8;
			if (event->name() != (i < 3U ? ca::sv::str{"one"} : ca::sv::str{"a longer name"}))
				return 9;
			if (i == 2U)
				cookie = event->cookie();
			else if (event->cookie() != (i == 3U ? cookie : 0U))
				return 10;
		}
		if (cookie == 0U || got->next() || got->left() != 0U)
			return 11;

		for (ca::usz cut = 0U; cut < size; ++cut) {
			ca::sys::inotify_events part{ca::span<const ca::byte>{buffer, cut}};
			ca::usz whole = 0U;
			while (part.next())
				++whole;
			if (whole >= 5U || part.left() != 0U)
				return 12;
		}

		if (!ca::sys::inotify_remove(*fd, *watch))
			return 13;
		auto last = ca::sys::inotify_read(*fd, buffer);
		if (!last)
			return 14;
		const auto ignored = last->next();
		if (!ignored || !ignored->has(events::ignored) || ignored->watch() != *watch || !ignored->name().empty())
			return 15;

		const auto gone = ca::sys::inotify_remove(*fd, *watch);
		const auto absent = ca::sys::inotify_add(*fd, "absent", events::modified);
		const auto small = ca::sys::inotify_read(*fd, ca::span<ca::byte>{buffer, ca::sys::inotify_minimum_buffer - 1U});
		const auto flags = ca::sys::inotify_init(1);
		if (gone || gone.error() != ca::errc::invalid_argument || absent || absent.error() != ca::errc::no_entry)
			return 16;
		if (small || small.error() != ca::errc::invalid_argument || flags || flags.error() != ca::errc::invalid_argument)
			return 17;
		return ca::sys::close(*fd) && ca::sys::chdir("..") ? 0 : 18;
	}

} // namespace

auto main(void) -> int {

	char dir[] = "/tmp/ca_inotify_XXXXXX";
	if (!ca::sys::mkdtemp(dir))
		return 1;
	const int failed = check(dir);
	if (failed != 0)
		return failed;
	return ca::sys::rmdir(dir) ? 0 : 19;
}
