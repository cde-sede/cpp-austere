// expect: exit 0
// link: both
#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/debug/trap.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/is_trivially_destructible.hpp"
#include "2-vocabulary/ask.hpp"
#include "2-vocabulary/executor/is_executor.hpp"
#include "2-vocabulary/executor/work_item.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/latch.hpp"
#include "3-system/trace/fail.hpp"
#include "3-system/trace/of.hpp"
#include "4-lifecycle/handler.hpp"
#include "4-lifecycle/memory/arena.hpp"
#include "4-lifecycle/unique.hpp"
#include "4-lifecycle/with.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/io/task.hpp"
#include "6-resources/thread/start.hpp"
#include "6-resources/thread/thread_pool.hpp"

using pool_type = ca::thread_pool<>;

static_assert(ca::is_trivially_destructible<pool_type> && ca::is_trivially_destructible<ca::job<int>>);
static_assert(sizeof(pool_type) == sizeof(void*) && sizeof(ca::job<int>) == 2U * sizeof(void*));
static_assert(ca::is_executor<pool_type> && ca::is_executor<ca::io::reactor> && !ca::is_executor<int>);

struct reactor_only final : ca::io::task<reactor_only> {
	auto on_posted(ca::io::reactor&) noexcept -> void {}
};

template <typename E, typename T>
concept takes = requires (E& executor, T& item) { executor.post(item); };

static_assert(takes<ca::io::reactor, reactor_only> && !takes<pool_type, reactor_only>);

struct counter final : ca::work_item<counter> {
	ca::atomic<int> runs{0};
	ca::atomic<int> canceled{0};
	auto on_run(void) noexcept -> void { runs.fetch_add(1); }
	auto on_canceled(void) noexcept -> void { canceled.fetch_add(1); }
};

struct counted final {
	int* _destroyed;
	explicit counted(int* const destroyed) noexcept : _destroyed{destroyed} {}
	counted(counted&& other) noexcept : _destroyed{other._destroyed} { other._destroyed = nullptr; }
	~counted(void) noexcept {
		if (_destroyed != nullptr)
			++*_destroyed;
	}
	auto operator()(void) noexcept -> int { return 5; }
};

static auto lifecycle(void) noexcept -> int {
	pool_type none{};
	counter item{};
	if (none.is_live() || none.size() != 0U || none.queued() != 0U || none.cancel() != 0U || !none.cleanup())
		return 1;
	auto refused = none.start([](void) noexcept {});
	if (refused || refused.error() != ca::errc::invalid_argument || none.post(item) || item.is_posted())
		return 2;
	auto empty = pool_type::make(0U);
	auto huge = pool_type::make(~ca::usz{0U});
	auto small = pool_type::make(3U, 1U);
	if (empty || huge || small || small.error() != ca::errc::invalid_argument)
		return 3;
	for (int i = 0; i < 20; ++i) {
		auto idle = pool_type::make(4U);
		if (!idle || idle->size() != 4U || !idle->cleanup() || idle->is_live())
			return 4;
	}
	auto standard = pool_type::make();
	if (!standard || standard->size() == 0U)
		return 5;
	none = ca::move(*standard);
	if (standard->is_live() || !none.is_live())
		return 6;
	auto late = none.start([](void) noexcept { return 7; });
	if (!late || !none.cleanup() || !late->is_finished())
		return 7;
	auto seven = late->join();
	return seven && *seven == 7 ? 0 : 8;
}

static auto results(void) noexcept -> int {
	auto pool = pool_type::make(3U);
	if (!pool)
		return 11;
	auto value = pool->start([](void) noexcept { return ca::unique<int>::make(9); });
	static_assert(ca::is_same<decltype(value), ca::result<ca::job<ca::unique<int>>>>);
	if (!value)
		return 12;
	auto got = value->join();
	if (!got || **got != 9 || !got->cleanup() || value->is_live() || !value->cleanup())
		return 13;
	if (auto again = value->join(); again || again.error() != ca::errc::invalid_argument)
		return 14;
	auto dropped = pool->start([](void) noexcept { return ca::unique<int>::make(9); });
	if (!dropped || !dropped->cleanup())
		return 15;
	int destroyed = 0;
	auto moved = pool->start(counted{&destroyed});
	if (!moved || !moved->join() || destroyed != 1)
		return 16;

	auto failing = pool->start([](void) noexcept -> ca::result<int> { return ca::trace::fail(ca::errc::no_entry, "in a job"); });
	auto trapping = pool->start([](void) noexcept { ca::trap("half way"); });
	auto asking = pool->start([](void) noexcept { return ca::ask("anyone", ca::errc::busy); });
	if (!failing || !trapping || !asking)
		return 17;
	auto failed = failing->join();
	if (failed || failed.error() != ca::errc::no_entry || ca::trace::of(failed.error()).frames()[0].message() != ca::sv::str{"in a job"})
		return 18;
	auto trapped = trapping->join();
	if (trapped || trapped.error() != ca::errc::not_recoverable || (ca_platform(linux) && ca::trace::of(trapped.error()).backtrace().size() == 0U))
		return 19;
	auto asked = asking->join();
	if (!asked || *asked)
		return 20;

	ca::latch go{1U};
	auto slow = pool->start([&go](void) noexcept { go.wait(); });
	if (!slow || slow->is_finished())
		return 21;
	auto early = slow->join_for(1000000);
	if (early || early.error() != ca::errc::timed_out || !slow->is_live())
		return 22;
	go.count_down();
	if (!slow->join_for(ca::i64{60} * 1000000000))
		return 23;
	return pool->cleanup() ? 0 : 24;
}

[[nodiscard]] static auto fibonacci(pool_type& pool, const int n) noexcept -> ca::result<int> {
	if (n < 2)
		return n;
	auto left = pool.start([&pool, n](void) noexcept { return fibonacci(pool, n - 1); });
	if (!left)
		return left.propagate();
	auto right = fibonacci(pool, n - 2);
	auto joined = left->join();
	if (!right || !joined)
		return ca::failure{ca::errc::io_error};
	return *joined + *right;
}

static auto nested(void) noexcept -> int {
	for (const ca::usz threads : {ca::usz{1U}, ca::usz{4U}}) {
		auto pool = pool_type::make(threads);
		if (!pool)
			return 31;
		auto root = pool->start([&pool](void) noexcept { return fibonacci(*pool, 15); });
		if (!root)
			return 32;
		auto got = root->join();
		if (!got || *got != 610 || !pool->cleanup())
			return 33;
	}

	auto pool = pool_type::make(1U);
	if (!pool)
		return 34;
	int offered = 0;
	auto outer = pool->start([&pool, &offered](void) noexcept -> ca::result<int> {
		int inner = 0;
		auto ran = ca::with(
			ca::handler{[&offered](const ca::trapped&) noexcept {
				++offered;
				return ca::verdict::resume;
			}},
			[&pool, &inner](void) noexcept -> ca::result<void> {
				auto asks = pool->start([](void) noexcept { return ca::ask("stays inside", ca::errc::busy); });
				auto traps = pool->start([](void) noexcept { ca::trap("in a helped job"); });
				if (!asks || !traps)
					return ca::failure{ca::errc::io_error};
				auto answer = asks->join();
				auto trapped = traps->join();
				inner = answer && !*answer && !trapped && trapped.error() == ca::errc::not_recoverable ? 1 : 2;
				return ca::ask("reaches the handler", ca::errc::busy) ? ca::result<void>{} : ca::result<void>{ca::failure{ca::errc::busy}};
			},
			[](const ca::error*) noexcept {});
		if (!ran)
			return ran.propagate();
		return inner;
	});
	if (!outer)
		return 35;
	auto isolated = outer->join();
	if (!isolated || *isolated != 1 || offered != 1)
		return 36;

	auto self_closing = pool->start([&pool](void) noexcept { return pool->cleanup(); });
	if (!self_closing)
		return 37;
	auto refused = self_closing->join();
	if (refused || refused.error() != ca::errc::busy || !pool->is_live())
		return 38;
	return pool->cleanup() ? 0 : 39;
}

static auto canceling(void) noexcept -> int {
	auto pool = pool_type::make(1U);
	if (!pool)
		return 41;
	ca::latch started{1U};
	ca::latch go{1U};
	auto running = pool->start([&started, &go](void) noexcept {
		started.count_down();
		go.wait();
		return 1;
	});
	if (!running)
		return 42;
	started.wait();
	int destroyed = 0;
	auto waiting = pool->start(counted{&destroyed});
	counter item{};
	if (!waiting || !pool->post(item) || !pool->post(item) || !item.is_posted() || pool->queued() != 2U)
		return 43;
	if (pool->cancel() != 2U || pool->queued() != 0U || item.is_posted() || item.canceled.load() != 1 || destroyed != 1)
		return 44;
	auto canceled = waiting->join();
	if (canceled || canceled.error() != ca::errc::canceled)
		return 45;
	if (!pool->post(item))
		return 46;
	go.count_down();
	auto one = running->join();
	if (!one || *one != 1 || !pool->cleanup())
		return 47;
	return item.runs.load() == 1 && item.canceled.load() == 1 ? 0 : 48;
}

static auto scopes(void) noexcept -> int {
	auto pool = pool_type::make(3U);
	if (!pool)
		return 51;
	int cells[100]{};
	auto filled = pool->scope([&cells](ca::job_scope<>& jobs) noexcept {
		for (int& cell : cells)
			jobs.start([&cell](void) noexcept { cell = 1; }).raise();
	});
	int sum = 0;
	for (const int cell : cells)
		sum += cell;
	if (!filled || sum != 100)
		return 52;

	ca::atomic<int> ended{0};
	auto failed = pool->scope([&ended](ca::job_scope<>& jobs) noexcept {
		jobs.start([&ended](void) noexcept { ended.fetch_add(1); }).raise();
		jobs.start([](void) noexcept -> ca::result<void> { return ca::trace::fail(ca::errc::no_entry, "first started"); }).raise();
		jobs.start([](void) noexcept -> ca::result<void> { return ca::trace::fail(ca::errc::busy, "second"); }).raise();
		jobs.start([&ended](void) noexcept { ended.fetch_add(1); }).raise();
	});
	if (failed || failed.error() != ca::errc::no_entry || ended.load() != 2 || ca::trace::of(failed.error()).frames()[0].message() != ca::sv::str{"first started"})
		return 53;
	auto trapped = pool->scope([&ended](ca::job_scope<>& jobs) noexcept {
		jobs.start([&ended](void) noexcept { ended.fetch_add(1); }).raise();
		ca::trap("in the body");
	});
	if (trapped || trapped.error() != ca::errc::not_recoverable || ended.load() != 3)
		return 54;
	pool_type none{};
	auto refused = none.scope([](ca::job_scope<>& jobs) noexcept { return jobs.start([](void) noexcept {}); });
	if (refused || refused.error() != ca::errc::invalid_argument || !pool->cleanup())
		return 55;

	auto memory = ca::arena::make();
	if (!memory)
		return 56;
	using arena_pool = ca::thread_pool<decltype(memory->allocator())>;
	auto lent = arena_pool::make_in(memory->allocator(), 2U);
	if (!lent)
		return 57;
	auto five = lent->start([](void) noexcept { return 5; });
	if (!five)
		return 58;
	auto got = five->join();
	return got && *got == 5 && lent->cleanup() && memory->cleanup() ? 0 : 59;
}

static auto contended(void) noexcept -> int {
	constexpr int THREADS = 4;
	constexpr int ROUNDS = 5000;
	auto pool = pool_type::make(3U);
	if (!pool)
		return 61;
	ca::atomic<int> total{0};
	auto produced = ca::threads::scope([&pool, &total](ca::thread_scope<>& threads) noexcept {
		for (int t = 0; t < THREADS; ++t)
			threads.start([&pool, &total](void) noexcept -> ca::result<void> {
				ca::dynamic_array<ca::job<int>> jobs{};
				for (int i = 0; i < ROUNDS; ++i) {
					auto job = pool->start([&total, i](void) noexcept {
						total.fetch_add(1);
						return i;
					});
					if (!job)
						return job.propagate();
					if (auto kept = jobs.append(ca::move(*job)); !kept)
						return kept.propagate();
				}
				for (int i = 0; i < ROUNDS; ++i) {
					auto got = jobs[static_cast<ca::usz>(i)].join();
					if (!got || *got != i)
						return ca::failure{ca::errc::io_error};
				}
				return jobs.cleanup();
			}).raise();
	});
	return produced && total.load() == THREADS * ROUNDS && pool->cleanup() ? 0 : 62;
}

static auto on_a_reactor(void) noexcept -> int {
	auto r = ca::io::reactor::make();
	if (!r)
		return 71;
	counter item{};
	if (!r->post(item) || !r->post(item) || !r->run() || item.runs.load() != 1 || item.is_posted())
		return 72;
	reactor_only task{};
	if (!r->post(task) || !r->run() || task.is_posted())
		return 73;
	if (!r->post(item) || !r->post(task) || !r->cleanup() || item.is_posted() || task.is_posted())
		return 74;
	return item.runs.load() == 1 && item.canceled.load() == 1 ? 0 : 75;
}

auto main(void) -> int {
	for (auto* const part : {&lifecycle, &results, &nested, &canceling, &scopes, &contended, &on_a_reactor})
		if (const int status = part(); status != 0)
			return status;
	return 0;
}
