// expect: exit 0
// link: both
// ca::io::signal_watcher: signals in kernel order as ordinary calls, one call for several sent
// together, only what start() blocked unblocked by cleanup(), an already blocked signal left
// blocked, cleanup() from on_signal, a pending signal delivered to its handler after cleanup,
// refused sets.
#include "3-system/error/errc.hpp"
#include "3-system/process/getpid.hpp"
#include "3-system/process/kill.hpp"
#include "3-system/process/sigaction.hpp"
#include "3-system/process/signals.hpp"
#include "3-system/process/sigprocmask.hpp"
#include "3-system/process/sigqueue.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/io/signal_watcher.hpp"

namespace {

	namespace signals = ca::sys::signals;

	struct counter final : ca::io::signal_watcher<counter> {

		int seen[65]{};
		int order[8]{};
		int calls{0};
		int last_value{0};
		bool leaves{false};
		bool failed{false};

		auto on_signal(ca::io::reactor&, const ca::sys::signal_info& info) noexcept -> void {
			++seen[info.signal()];
			if (calls < 8)
				order[calls] = info.signal();
			++calls;
			if (info.queued())
				last_value = static_cast<int>(info.value());
			if (leaves)
				failed = !this->cleanup() || failed;
		}

	}; // struct counter

	volatile int handled = 0;

	auto on_user1(const int) noexcept -> void {
		handled = handled + 1;
	}

	auto blocked_now(void) noexcept -> ca::sys::signal_set {
		return *ca::sys::sigprocmask(ca::sys::mask_change::block, ca::sys::signal_set{}).raise();
	}

} // namespace

auto main(void) -> int {

	auto made = ca::io::reactor::make();
	if (!made)
		return 1;
	ca::io::reactor& r = *made;
	const ca::i32 me = ca::sys::getpid();

	ca::sys::signal_set mine{};
	mine.add(signals::hangup);
	if (!ca::sys::sigprocmask(ca::sys::mask_change::block, mine) || !ca::sys::sigaction(signals::user1, &on_user1))
		return 2;

	counter c{};
	ca::sys::signal_set wanted{};
	wanted.add(signals::hangup).add(signals::user1).add(signals::user2);
	if (!c.start(r, wanted) || !c.is_live() || c.blocked().contains(signals::hangup) || !c.blocked().contains(signals::user1))
		return 3;
	const auto twice = c.start(r, wanted);
	if (twice || twice.error() != ca::errc::busy)
		return 4;

	if (!ca::sys::sigqueue(me, signals::user2, 7) || !ca::sys::kill(me, signals::user1) || !ca::sys::kill(me, signals::user1) || !ca::sys::kill(me, signals::hangup))
		return 5;
	while (c.calls < 3)
		if (!r.run_once(1000000000))
			return 6;
	auto idle = r.run_once(0);
	if (!idle || *idle != 0U || c.calls != 3 || c.last_value != 7 || handled != 0)
		return 7;
	if (c.order[0] != signals::hangup || c.order[1] != signals::user1 || c.order[2] != signals::user2)
		return 8;

	if (!ca::sys::kill(me, signals::user1) || !c.cleanup() || handled != 1 || c.is_live() || r.watched() != 0U || !c.cleanup())
		return 9;
	const ca::sys::signal_set after = blocked_now();
	if (!after.contains(signals::hangup) || after.contains(signals::user1) || after.contains(signals::user2))
		return 10;

	c.leaves = true;
	c.calls = 0;
	if (!c.start(r, wanted) || !ca::sys::kill(me, signals::user2) || !ca::sys::kill(me, signals::hangup))
		return 11;
	if (!ca::sys::sigaction(signals::user2, &on_user1) || !r.run())
		return 12;
	if (c.calls != 1 || c.failed || c.is_live() || c.order[0] != signals::hangup || handled != 2)
		return 13;

	ca::sys::signal_set refused{};
	const auto empty = c.start(r, refused);
	refused.add(signals::user1).add(signals::kill);
	const auto unblockable = c.start(r, refused);
	if (empty || empty.error() != ca::errc::invalid_argument || unblockable || unblockable.error() != ca::errc::invalid_argument)
		return 14;
	if (blocked_now() != after || c.is_live())
		return 15;

	ca::io::reactor closed{};
	const auto unwatchable = c.start(closed, wanted);
	if (unwatchable || c.is_live() || blocked_now() != after)
		return 16;
	return r.cleanup() ? 0 : 17;
}
