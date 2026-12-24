// expect: exit 0
// link: both
#include "1-primitives/debug/trap.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/is_trivially_destructible.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/latch.hpp"
#include "3-system/thread/yield.hpp"
#include "3-system/trace/fail.hpp"
#include "3-system/trace/of.hpp"
#include "4-lifecycle/memory/arena.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "6-resources/thread/scope.hpp"
#include "6-resources/thread/worker.hpp"

[[nodiscard]] static auto thread_mark(void) noexcept -> const void* {
	static thread_local char mark = 0;
	return &mark;
}

struct store final {
	const void* thread;
	int* ended;
	int calls{0};
	ca::error at_end{};

	auto cleanup(void) noexcept -> ca::result<void> {
		*ended = thread_mark() == thread ? calls : -1;
		if (!at_end.ok())
			return ca::failure{at_end};
		return {};
	}
};

using store_worker = ca::worker<store>;

static_assert(ca::is_trivially_destructible<store_worker>);

static auto lifecycle(void) noexcept -> int {
	store_worker none{};
	auto refused = none.start([](store&) noexcept {});
	if (none.is_live() || none.queued() != 0U || none.cancel() != 0U || !none.cleanup() || refused || refused.error() != ca::errc::invalid_argument)
		return 1;
	int ended = 0;
	const void* const here = thread_mark();
	auto made = store_worker::make([&ended](void) noexcept { return store{thread_mark(), &ended}; });
	if (!made || !made->is_live())
		return 2;
	none = ca::move(*made);
	if (made->is_live() || !made->cleanup() || !none.is_live())
		return 3;
	auto count = none.start([here](store& s) noexcept -> ca::result<int> {
		if (thread_mark() == here || thread_mark() != s.thread)
			return ca::failure{ca::errc::io_error};
		return ++s.calls;
	});
	static_assert(ca::is_same<decltype(count), ca::result<ca::job<int>>>);
	if (!count)
		return 4;
	auto one = count->join();
	if (!one || *one != 1)
		return 5;
	auto trapping = none.start([](store& s) noexcept {
		++s.calls;
		ca::trap("in the worker");
	});
	auto stopping = none.start([](store& s, const ca::stop_token stop) noexcept {
		while (!stop.requested())
			ca::sys::yield();
		return ++s.calls;
	});
	if (!trapping || !stopping || !stopping->request_stop())
		return 6;
	auto trapped = trapping->join();
	auto three = stopping->join();
	if (trapped || trapped.error() != ca::errc::not_recoverable || !three || *three != 3)
		return 7;
	auto closing = none.start([&none](store&) noexcept { return none.cleanup(); });
	if (!closing)
		return 8;
	auto busy = closing->join();
	if (busy || busy.error() != ca::errc::busy || !none.is_live())
		return 9;
	return none.cleanup() && !none.is_live() && ended == 3 && none.cleanup() ? 0 : 10;
}

static auto failures(void) noexcept -> int {
	auto failed = store_worker::make([](void) noexcept -> ca::result<store> { return ca::trace::fail(ca::errc::no_entry, "no store"); });
	if (failed || failed.error() != ca::errc::no_entry || ca::trace::of(failed.error()).frames()[0].message() != ca::sv::str{"no store"})
		return 21;
	auto trapped = ca::worker<int>::make([](void) noexcept -> int { ca::trap("building"); });
	if (trapped || trapped.error() != ca::errc::not_recoverable)
		return 22;
	auto small = ca::worker<int>::make([](void) noexcept { return 1; }, 1U);
	if (small || small.error() != ca::errc::invalid_argument)
		return 23;
	int ended = 0;
	auto unclean = store_worker::make([&ended](void) noexcept { return store{thread_mark(), &ended, 5, ca::errc::io_error}; });
	if (!unclean)
		return 24;
	auto closed = unclean->cleanup();
	return !closed && closed.error() == ca::errc::io_error && ended == 5 && !unclean->is_live() ? 0 : 25;
}

static auto ordering(void) noexcept -> int {
	auto log = ca::worker<ca::dynamic_array<int>>::make([](void) noexcept { return ca::dynamic_array<int>{}; });
	if (!log)
		return 31;
	ca::latch go{1U};
	auto blocking = log->start([&go](ca::dynamic_array<int>&) noexcept { go.wait(); });
	ca::dynamic_array<ca::job<void>> jobs{};
	for (int i = 0; i < 100; ++i) {
		auto job = log->start([i](ca::dynamic_array<int>& lines) noexcept -> ca::result<void> {
			auto kept = lines.append(i);
			return kept ? ca::result<void>{} : ca::result<void>{kept.propagate()};
		});
		if (!job || !jobs.append(ca::move(*job)))
			return 32;
	}
	int late = 0;
	auto nested = log->start([&log, &late](ca::dynamic_array<int>& lines) noexcept -> ca::result<int> {
		auto inner = log->start([](ca::dynamic_array<int>& same) noexcept { return static_cast<int>(same.size()); });
		if (!inner)
			return inner.propagate();
		auto after = log->start([&late](ca::dynamic_array<int>& same) noexcept { late = same[99U]; });
		if (!after)
			return after.propagate();
		static_cast<void>(lines);
		return inner->join();
	});
	if (!blocking || !nested)
		return 33;
	go.count_down();
	auto size = nested->join();
	if (!blocking->join() || !size || *size != 100)
		return 34;
	auto ordered = log->start([](ca::dynamic_array<int>& lines) noexcept {
		for (int i = 0; i < 100; ++i)
			if (lines[static_cast<ca::usz>(i)] != i)
				return false;
		return true;
	});
	if (!ordered)
		return 35;
	auto in_order = ordered->join();
	for (ca::job<void>& job : jobs)
		if (!job.join())
			return 36;
	return in_order && *in_order && jobs.cleanup() && log->cleanup() ? 0 : 37;
}

static auto shared(void) noexcept -> int {
	auto memory = ca::arena::make();
	if (!memory)
		return 41;
	using lent_worker = ca::worker<int, decltype(memory->allocator())>;
	auto lent = lent_worker::make_in(memory->allocator(), [](void) noexcept { return 4; });
	if (!lent || !lent->cleanup() || !memory->cleanup())
		return 42;

	auto total = ca::worker<int>::make([](void) noexcept { return 0; });
	if (!total)
		return 43;
	auto added = ca::threads::scope([&total](ca::thread_scope<>& threads) noexcept {
		for (int t = 0; t < 4; ++t)
			threads.start([&total](void) noexcept -> ca::result<void> {
				for (int i = 0; i < 1000; ++i) {
					auto job = total->start([](int& sum) noexcept { ++sum; });
					if (!job)
						return job.propagate();
					auto done = job->join();
					if (!done)
						return done;
				}
				return {};
			}).raise();
	});
	auto reading = total->start([](const int& sum) noexcept { return sum; });
	if (!added || !reading)
		return 44;
	auto sum = reading->join();
	return sum && *sum == 4000 && total->cleanup() ? 0 : 45;
}

auto main(void) -> int {
	for (auto* const part : {&lifecycle, &failures, &ordering, &shared})
		if (const int status = part(); status != 0)
			return status;
	return 0;
}
