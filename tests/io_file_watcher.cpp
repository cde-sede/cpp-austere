// expect: exit 0
// link: both
// ca::io::file_watcher: a directory's entries with names, a watched file ignored once deleted,
// remove, the kernel's queue overflowing (its limit read from /proc), cleanup() from a handler
// with events of the batch left, start again after.
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/chdir.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/file_events.hpp"
#include "3-system/file/mkdtemp.hpp"
#include "3-system/file/open.hpp"
#include "3-system/file/pwrite.hpp"
#include "3-system/file/read.hpp"
#include "3-system/file/rmdir.hpp"
#include "3-system/file/unlink.hpp"
#include "3-system/fs/options.hpp"
#include "6-resources/io/file_watcher.hpp"
#include "6-resources/io/reactor.hpp"

namespace events = ca::sys::file_events;

namespace {

	struct recorder final : ca::io::file_watcher<recorder> {

		ca::usz changes{0U};
		ca::usz created{0U};
		ca::usz deleted{0U};
		ca::usz overflows{0U};
		int ignored{-1};
		bool named{true};
		bool leaves{false};

		auto on_change(ca::io::reactor&, const ca::sys::inotify_event& event) noexcept -> void {
			++changes;
			created += event.has(events::created) ? 1U : 0U;
			deleted += event.has(events::deleted) ? 1U : 0U;
			if (event.has(events::created | events::deleted))
				named = named && event.name() == ca::sv::str{"entry"};
			if (leaves)
				(void)this->cleanup();
		}

		auto on_overflow(ca::io::reactor&) noexcept -> void {
			++overflows;
		}

		auto on_ignored(ca::io::reactor&, const int watch) noexcept -> void {
			ignored = watch;
		}

	}; // struct recorder

	constexpr int CREATE = ca::fs::access::READ_WRITE | ca::fs::create_t::OPEN_VALUE;

	auto touch(void) noexcept -> bool {
		const auto fd = ca::sys::open("entry", CREATE, 0600U);
		return fd && ca::sys::close(*fd) && ca::sys::unlink("entry");
	}

	auto drain(ca::io::reactor& r) noexcept -> bool {
		for (;;) {
			const auto ran = r.run_once(0);
			if (!ran)
				return false;
			if (*ran == 0U)
				return true;
		}
	}

	auto queue_limit(void) noexcept -> ca::usz {
		const auto fd = ca::sys::open("/proc/sys/fs/inotify/max_queued_events", ca::fs::access::READ_ONLY, 0U);
		if (!fd)
			return 0U;
		char digits[32];
		const auto size = ca::sys::read(*fd, digits);
		(void)ca::sys::close(*fd);
		ca::usz limit = 0U;
		for (ca::usz i = 0U; size && i < *size && digits[i] >= '0' && digits[i] <= '9'; ++i)
			limit = limit * 10U + static_cast<ca::usz>(digits[i] - '0');
		return limit;
	}

	auto check(ca::io::reactor& r) noexcept -> int {

		recorder w{};
		const auto early = w.add(".", events::created);
		if (early || early.error() != ca::errc::bad_descriptor || !w.start(r))
			return 4;
		const auto twice = w.start(r);
		if (twice || twice.error() != ca::errc::busy)
			return 5;
		const auto here = w.add(".", events::created | events::deleted);
		if (!here || !touch() || !drain(r) || w.changes != 2U || w.created != 1U || w.deleted != 1U || !w.named)
			return 6;

		const auto fd = ca::sys::open("file", CREATE, 0600U);
		if (!fd)
			return 7;
		const auto file = w.add("file", events::modified);
		if (!w.remove(*here) || !drain(r) || w.ignored != *here || !file || w.changes != 3U)
			return 8;
		if (!ca::sys::pwrite(*fd, ca::sv::str{"x"}, 0U) || !drain(r) || w.changes != 4U)
			return 9;
		if (!ca::sys::unlink("file") || !ca::sys::close(*fd) || !drain(r) || w.ignored != *file)
			return 10;

		const ca::usz limit = queue_limit();
		if (limit != 0U && limit <= 65536U) {
			if (!w.add(".", events::created | events::deleted))
				return 11;
			for (ca::usz i = 0U; i <= limit / 2U; ++i)
				if (!touch())
					return 12;
			w.changes = 0U;
			if (!drain(r) || w.overflows != 1U || w.changes != limit)
				return 13;
		}

		if (!w.cleanup() || w.is_live() || r.watched() != 0U || !w.cleanup())
			return 14;
		w.leaves = true;
		w.changes = 0U;
		if (!w.start(r) || !w.add(".", events::created | events::deleted) || !touch() || !touch() || !r.run())
			return 15;
		return w.changes == 1U && !w.is_live() && r.watched() == 0U ? 0 : 16;
	}

} // namespace

auto main(void) -> int {

	auto r = ca::io::reactor::make();
	if (!r)
		return 1;
	char dir[] = "/tmp/ca_file_watcher_XXXXXX";
	if (!ca::sys::mkdtemp(dir) || !ca::sys::chdir(dir))
		return 2;
	const int failed = check(*r);
	if (failed != 0)
		return failed;
	return ca::sys::rmdir(dir) && r->cleanup() ? 0 : 3;
}
