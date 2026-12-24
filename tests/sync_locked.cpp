// expect: exit 0
#include "1-primitives/debug/trap.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "2-vocabulary/ask.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/mutex.hpp"
#include "3-system/trace/of.hpp"
#include "4-lifecycle/handler.hpp"
#include "4-lifecycle/sync/guarded.hpp"
#include "4-lifecycle/sync/locked.hpp"
#include "4-lifecycle/unique.hpp"
#include "4-lifecycle/with.hpp"
#include "6-resources/thread/scope.hpp"

static constinit ca::mutex lock;
static constinit ca::guarded<long> counter{0};
static int global = 4;

static auto single(void) noexcept -> int {
	if (ca::locked(lock, [](void) noexcept { return lock.is_locked() ? 7 : 0; }) != 7 || lock.is_locked())
		return 1;
	static_assert(ca::is_same<decltype(ca::locked(lock, [](void) noexcept -> int& { return global; })), int&>);
	if (&ca::locked(lock, [](void) noexcept -> int& { return global; }) != &global)
		return 2;
	auto owner = ca::locked(lock, [](void) noexcept { return ca::unique<int>::make(3); });
	if (!owner || **owner != 3 || !owner->cleanup())
		return 3;

	ca::mutex inner{};
	auto trapped = ca::with(
		[&inner](void) noexcept {
			ca::locked(lock, [&inner](void) noexcept {
				ca::locked(inner, [](void) noexcept { ca::trap("inside"); });
			});
		},
		[](const ca::error*) noexcept {});
	if (trapped || trapped.error() != ca::errc::not_recoverable || lock.is_locked() || inner.is_locked())
		return 4;
	if (ca::trace::of(trapped.error()).frames().size() != 1U)
		return 5;

	auto resumed = ca::with(
		ca::handler{[](const ca::trapped& trap) noexcept { return trap.resumable() ? ca::verdict::resume : ca::verdict::take; }},
		[](void) noexcept {
			const bool held = ca::locked(lock, [](void) noexcept { return ca::ask("go on", ca::errc::busy) && lock.is_locked(); });
			if (!held)
				ca::trap("not resumed under the lock");
			ca::trap("the context is still there");
		},
		[](const ca::error*) noexcept {});
	if (resumed || ca::trace::of(resumed.error()).frames()[0].message() != ca::sv::str{"the context is still there"})
		return 6;
	if (ca::locked(lock, [](void) noexcept { return ca::ask("nobody", ca::errc::busy); }) || lock.is_locked())
		return 7;

	ca::guarded<ca::unique<int>> boxed{};
	auto filled = boxed.with([](ca::unique<int>& box) noexcept -> ca::result<void> {
		auto made = ca::unique<int>::make(1);
		if (!made)
			return made.propagate();
		box = ca::move(*made);
		return {};
	});
	return filled && *boxed.unguarded() == 1 && boxed.cleanup() && !boxed.unguarded().holds() ? 0 : 8;
}

static auto shared(void) noexcept -> int {
	auto counted = ca::threads::scope([](ca::thread_scope<>& threads) noexcept {
		for (int t = 0; t < 8; ++t)
			threads.start([](void) noexcept {
				for (int i = 0; i < 20000; ++i) {
					if (i % 1000 != 0) {
						counter.with([](long& n) noexcept { ++n; });
						continue;
					}
					static_cast<void>(ca::with(
						[](void) noexcept {
							counter.with([](long& n) noexcept {
								++n;
								ca::trap("counted all the same");
							});
						},
						[](const ca::error*) noexcept {}));
				}
			}).raise();
	});
	if (!counted || counter.unguarded() != 160000)
		return 11;

	ca::guarded<int> queued{0};
	ca::condition changed{};
	long taken = 0;
	auto passed = ca::threads::scope([&](ca::thread_scope<>& threads) noexcept {
		threads.start([&](void) noexcept {
			for (int i = 0; i < 5000; ++i) {
				queued.with_when(changed, [](const int& n) noexcept { return n < 4; }, [](int& n) noexcept { ++n; });
				changed.notify_all();
			}
		}).raise();
		threads.start([&](void) noexcept {
			for (int i = 0; i < 5000; ++i) {
				taken += queued.with_when(changed, [](const int& n) noexcept { return n > 0; }, [](int& n) noexcept { return --n, 1; });
				changed.notify_all();
			}
		}).raise();
	});
	return passed && taken == 5000 && queued.unguarded() == 0 ? 0 : 12;
}

auto main(void) -> int {
	const int status = single();
	return status != 0 ? status : shared();
}
