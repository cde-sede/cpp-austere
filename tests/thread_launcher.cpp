// expect: exit 0
// link: both
#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/debug/trap.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "2-vocabulary/ask.hpp"
#include "2-vocabulary/executor/work_item.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/latch.hpp"
#include "3-system/trace/fail.hpp"
#include "3-system/trace/of.hpp"
#include "4-lifecycle/handler.hpp"
#include "4-lifecycle/with.hpp"
#include "6-resources/thread/fresh.hpp"
#include "6-resources/thread/inlined.hpp"
#include "6-resources/thread/is_launcher.hpp"
#include "6-resources/thread/thread_pool.hpp"

[[nodiscard]] static auto thread_mark(void) noexcept -> const void* {
	static thread_local char mark = 0;
	return &mark;
}

static_assert(ca::is_launcher<ca::thread_pool<>> && ca::is_launcher<const ca::threads::fresh_t> && ca::is_launcher<const ca::threads::inlined_t>);
static_assert(!ca::is_launcher<int> && !ca::is_launcher<ca::thread_scope<>> && !ca::is_launcher<ca::latch>);

template <ca::is_launcher L>
[[nodiscard]] static auto fill(L& launcher, int (&cells)[16]) noexcept -> ca::result<void> {
	return launcher.scope([&cells](auto& group) noexcept -> ca::result<void> {
		for (int& cell : cells) {
			auto started = group.start([&cell](void) noexcept { cell += 3; });
			if (!started)
				return started;
		}
		return {};
	});
}

template <ca::is_launcher L>
static auto everywhere(L& launcher, const int base) noexcept -> int {
	int cells[16]{};
	if (!fill(launcher, cells))
		return base + 1;
	for (const int cell : cells)
		if (cell != 3)
			return base + 2;
	auto value = launcher.start([](void) noexcept -> ca::result<int> { return 6; });
	auto failing = launcher.start([](void) noexcept -> ca::result<int> { return ca::trace::fail(ca::errc::busy, "launched"); });
	auto trapping = launcher.start([](void) noexcept { ca::trap("launched"); });
	if (!value || !failing || !trapping)
		return base + 3;
	auto trapped = trapping->join();
	if (trapped || trapped.error() != ca::errc::not_recoverable || (ca_platform(linux) && ca::trace::of(trapped.error()).backtrace().size() == 0U))
		return base + 4;
	auto failed = failing->join();
	if (failed || failed.error() != ca::errc::busy || ca::trace::of(failed.error()).frames()[0].message() != ca::sv::str{"launched"})
		return base + 5;
	auto six = value->join();
	return six && *six == 6 ? 0 : base + 6;
}

static auto inlined(void) noexcept -> int {
	int calls = 0;
	const void* const here = thread_mark();
	auto job = ca::threads::inlined.start([&calls](void) noexcept {
		++calls;
		return thread_mark();
	});
	if (calls != 1 || !job || !job->is_finished())
		return 41;
	auto there = job->join();
	if (!there || *there != here)
		return 42;
	int offered = 0;
	auto ran = ca::with(
		ca::handler{[&offered](const ca::trapped&) noexcept {
			++offered;
			return ca::verdict::resume;
		}},
		[](void) noexcept -> ca::result<void> {
			auto asking = ca::threads::inlined.start([](void) noexcept { return ca::ask("inside", ca::errc::busy); });
			if (!asking)
				return asking.propagate();
			auto answer = asking->join();
			return answer && !*answer && ca::ask("outside", ca::errc::busy) ? ca::result<void>{} : ca::result<void>{ca::failure{ca::errc::io_error}};
		},
		[](const ca::error*) noexcept {});
	return ran && offered == 1 ? 0 : 43;
}

struct counter final : ca::work_item<counter> {
	ca::atomic<int> runs{0};
	ca::atomic<int> canceled{0};
	auto on_run(void) noexcept -> void { runs.fetch_add(1); }
	auto on_canceled(void) noexcept -> void { canceled.fetch_add(1); }
};

static auto withdrawing(void) noexcept -> int {
	ca::thread_pool<> none{};
	counter items[3]{};
	if (none.withdraw(items[0]))
		return 51;
	auto pool = ca::thread_pool<>::make(1U);
	if (!pool)
		return 52;
	ca::latch started{1U};
	ca::latch go{1U};
	auto blocking = pool->start([&started, &go](void) noexcept {
		started.count_down();
		go.wait();
	});
	if (!blocking)
		return 53;
	started.wait();
	for (counter& item : items)
		if (pool->withdraw(item) || !pool->post(item))
			return 54;
	if (!pool->withdraw(items[1]) || pool->withdraw(items[1]) || items[1].is_posted() || pool->queued() != 2U)
		return 55;
	if (!pool->withdraw(items[2]) || !pool->post(items[2]) || !pool->withdraw(items[0]) || pool->queued() != 1U)
		return 56;
	go.count_down();
	if (!blocking->join() || !pool->cleanup() || pool->withdraw(items[2]))
		return 57;
	for (counter& item : items)
		if (item.canceled.load() != 0 || item.runs.load() != (&item == &items[2] ? 1 : 0))
			return 58;
	return 0;
}

auto main(void) -> int {
	auto pool = ca::thread_pool<>::make(3U);
	if (!pool)
		return 1;
	if (const int status = everywhere(*pool, 10); status != 0)
		return status;
	if (const int status = everywhere(ca::threads::fresh, 20); status != 0)
		return status;
	if (const int status = everywhere(ca::threads::inlined, 30); status != 0)
		return status;
	for (auto* const part : {&inlined, &withdrawing})
		if (const int status = part(); status != 0)
			return status;
	return pool->cleanup() ? 0 : 2;
}
