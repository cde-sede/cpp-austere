// expect: exit 0
#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/debug/trap.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/latch.hpp"
#include "3-system/thread/yield.hpp"
#include "3-system/trace/fail.hpp"
#include "3-system/trace/of.hpp"
#include "4-lifecycle/memory/arena.hpp"
#include "4-lifecycle/with.hpp"
#include "6-resources/thread/scope.hpp"

static ca::atomic<int> ended{0};

static auto linger(void) noexcept -> void {
	for (int i = 0; i < 200; ++i)
		ca::sys::yield();
	ended.fetch_add(1);
}

auto main(void) -> int {
	int cells[8]{};
	auto filled = ca::threads::scope([&cells](ca::thread_scope<>& threads) noexcept {
		for (int& cell : cells)
			threads.start([&cell](void) noexcept { cell = 1; }).raise();
	});
	int sum = 0;
	for (const int cell : cells)
		sum += cell;
	if (!filled || sum != 8)
		return 1;

	ca::latch second_failed{1U};
	auto failed = ca::threads::scope([&second_failed](ca::thread_scope<>& threads) noexcept {
		threads.start(&linger).raise();
		threads.start([&second_failed](void) noexcept -> ca::result<void> {
			second_failed.wait();
			return ca::trace::fail(ca::errc::no_entry, "first started");
		}).raise();
		threads.start([&second_failed](void) noexcept -> ca::result<void> {
			second_failed.count_down();
			return ca::trace::fail(ca::errc::busy, "first ended");
		}).raise();
		threads.start(&linger).raise();
	});
	if (failed || failed.error() != ca::errc::no_entry || ended.load() != 2)
		return 2;
	if (ca::trace::of(failed.error()).frames()[0].message() != ca::sv::str{"first started"})
		return 3;

	auto trapped = ca::threads::scope([](ca::thread_scope<>& threads) noexcept {
		threads.start([](void) noexcept { ca::trap("in a thread"); }).raise();
		threads.start(&linger).raise();
		ca::trap("in the body");
	});
	if (trapped || trapped.error() != ca::errc::not_recoverable || ended.load() != 3)
		return 4;
	if (ca::trace::of(trapped.error()).frames()[0].message() != ca::sv::str{"in the body"})
		return 5;

	auto returned = ca::threads::scope([](ca::thread_scope<>& threads) noexcept -> ca::result<void> {
		threads.start(&linger).raise();
		return ca::failure{ca::errc::access_denied};
	});
	if (returned || returned.error() != ca::errc::access_denied || ended.load() != 4)
		return 6;

	auto memory = ca::arena::make();
	if (!memory)
		return 7;
	auto nested = ca::threads::scope_in(*memory, [](auto& threads) noexcept {
		threads.start([](void) noexcept -> ca::result<void> {
			return ca::threads::scope([](ca::thread_scope<>& inner) noexcept {
				inner.start([](void) noexcept { ca::trap("deep"); }).raise();
			});
		}).raise();
	});
	if (nested || ca::trace::of(nested.error()).frames()[0].message() != ca::sv::str{"deep"})
		return 8;

	ca::thread_scope<> by_hand{};
	if (!by_hand.start(&linger) || by_hand.size() != 1U || by_hand.start(&linger, 1U) || by_hand.size() != 1U)
		return 9;
	if (!by_hand.join() || by_hand.size() != 0U || ended.load() != 5 || !by_hand.cleanup())
		return 10;
	return memory->cleanup() ? 0 : 11;
}
