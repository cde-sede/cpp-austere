// expect: exit 0
// link: both
#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/debug/trap.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "2-vocabulary/ask.hpp"
#include "2-vocabulary/span.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/latch.hpp"
#include "3-system/trace/fail.hpp"
#include "3-system/trace/of.hpp"
#include "4-lifecycle/handler.hpp"
#include "4-lifecycle/unique.hpp"
#include "4-lifecycle/with.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "6-resources/parallel/for_each.hpp"
#include "6-resources/parallel/for_range.hpp"
#include "6-resources/parallel/invoke.hpp"
#include "6-resources/parallel/reduce.hpp"
#include "6-resources/thread/scope.hpp"

using pool_type = ca::thread_pool<>;

static_assert(ca::parallel::is_place<pool_type> && ca::parallel::is_place<const ca::threads::inlined_t> && !ca::parallel::is_place<int>);

static int cells[10000];

template <typename P>
static auto ranges(P& place) noexcept -> int {
	for (const ca::usz count : {ca::usz{0U}, ca::usz{1U}, ca::usz{2U}, ca::usz{97U}, ca::usz{10000U}})
		for (const ca::usz grain : {ca::usz{0U}, ca::usz{1U}, ca::usz{64U}, ca::usz{20000U}, ~ca::usz{0U}}) {
			for (int& cell : cells)
				cell = 0;
			ca::atomic<bool> small{false};
			auto swept = ca::parallel::for_range(place, 0U, count, grain, [&small, count, grain](const ca::usz first, const ca::usz last) noexcept {
				if (first >= last || (last - first < grain && last != count))
					small.store(true);
				for (ca::usz i = first; i < last; ++i)
					++cells[i];
			});
			if (!swept || small.load())
				return 1;
			for (ca::usz i = 0U; i < 10000U; ++i)
				if (cells[i] != (i < count ? 1 : 0))
					return 2;
		}
	ca::atomic<ca::u64> sum{0U};
	auto high = ca::parallel::for_range(place, ~ca::usz{0U} - 100U, ~ca::usz{0U}, [&sum](const ca::usz first, const ca::usz last) noexcept { sum.fetch_add(last - first); });
	auto backwards = ca::parallel::for_range(place, 5U, 3U, [&sum](ca::usz, ca::usz) noexcept { sum.fetch_add(1000U); });
	return high && backwards && sum.load() == 100U ? 0 : 3;
}

template <typename P>
static auto elements(P& place) noexcept -> int {
	int array[300]{};
	auto counted = ca::parallel::for_each(place, array, [&array](int& e) noexcept { e = static_cast<int>(&e - array); });
	if (!counted)
		return 11;
	ca::dynamic_array<int> copy{};
	for (const int e : array)
		if (!copy.append(e))
			return 12;
	const auto& view = copy;
	auto checked = ca::parallel::for_each(place, view, [&view](const int& e) noexcept -> ca::result<void> {
		return &e == &view[static_cast<ca::usz>(e)] ? ca::result<void>{} : ca::result<void>{ca::failure{ca::errc::io_error}};
	});
	auto doubled = ca::parallel::for_each(place, ca::span<int>{copy}, [](int& e) noexcept { e *= 2; });
	if (!checked || !doubled || copy[299U] != 598)
		return 13;

	auto total = ca::parallel::reduce(place, copy, ca::u64{0U},
		[](const ca::u64 sum, const int& e) noexcept { return sum + static_cast<ca::u64>(e); },
		[](const ca::u64 a, const ca::u64 b) noexcept { return a + b; });
	static_assert(ca::is_same<decltype(total), ca::result<ca::u64>>);
	if (!total || *total != 89700U || !copy.cleanup())
		return 14;
	auto none = ca::parallel::reduce(place, ca::span<int>{}, 42, [](int, int) noexcept { return 0; }, [](int, int) noexcept { return 0; });
	if (!none || *none != 42)
		return 15;

	const char letters[] = {'t', 'h', 'e', ' ', 'o', 'r', 'd', 'e', 'r', ' ', 'o', 'f', ' ', 'p', 'a', 'r', 't', 's', ' ', 'i', 's', ' ', 'k', 'e', 'p', 't', '.', ' ', 'a', 'l', 'w', 'a', 'y', 's'};
	auto joined = ca::parallel::reduce(place, letters, ca::u64{7U},
		[](const ca::u64 hash, const char& c) noexcept { return hash == 7U ? static_cast<ca::u64>(c) : hash; },
		[](const ca::u64 a, ca::u64) noexcept { return a; });
	return joined && *joined == static_cast<ca::u64>('t') ? 0 : 16;
}

template <typename P>
static auto failures(P& place) noexcept -> int {
	ca::atomic<int> calls{0};
	auto failed = ca::parallel::for_range(place, 0U, 1000U, [&calls](const ca::usz first, ca::usz) noexcept -> ca::result<void> {
		calls.fetch_add(1);
		if (first == 0U)
			return ca::trace::fail(ca::errc::no_entry, "first part");
		return {};
	});
	if (failed || failed.error() != ca::errc::no_entry || ca::trace::of(failed.error()).frames()[0].message() != ca::sv::str{"first part"})
		return 21;
	auto lowest = ca::parallel::for_each(place, cells, [](int&) noexcept -> ca::result<void> { return ca::failure{ca::errc::busy}; });
	if (lowest || lowest.error() != ca::errc::busy)
		return 22;
	auto trapped = ca::parallel::for_each(place, cells, [](int& cell) noexcept {
		if (&cell == &cells[5000])
			ca::trap("one element");
	});
	if (trapped || trapped.error() != ca::errc::not_recoverable || (ca_platform(linux) && ca::trace::of(trapped.error()).backtrace().size() == 0U))
		return 23;
	auto folding = ca::parallel::reduce(place, cells, 0,
		[](int, int&) noexcept -> ca::result<int> { return ca::failure{ca::errc::out_of_range}; },
		[](const int a, const int b) noexcept { return a + b; });
	auto combining = ca::parallel::reduce(place, cells, 0,
		[](const int a, int&) noexcept { return a; },
		[](int, int) noexcept -> int { ca::trap("combining"); });
	if (folding || folding.error() != ca::errc::out_of_range || combining || combining.error() != ca::errc::not_recoverable)
		return 24;

	int offered = 0;
	auto isolated = ca::with(
		ca::handler{[&offered](const ca::trapped&) noexcept {
			++offered;
			return ca::verdict::resume;
		}},
		[&place](void) noexcept -> ca::result<void> {
			return ca::parallel::for_range(place, 0U, 50U, [](ca::usz, ca::usz) noexcept -> ca::result<void> {
				return ca::ask("inside", ca::errc::busy) ? ca::result<void>{ca::failure{ca::errc::io_error}} : ca::result<void>{};
			});
		},
		[](const ca::error*) noexcept {});
	return isolated && offered == 0 ? 0 : 25;
}

template <typename P>
static auto invoking(P& place) noexcept -> int {
	auto both = ca::parallel::invoke(place,
		[](void) noexcept -> ca::result<int> { return 5; },
		[](void) noexcept { return 'x'; },
		[](void) noexcept { return ca::unique<int>::make(8); });
	static_assert(ca::is_same<decltype(both), ca::result<ca::tuple<int, char, ca::unique<int>>>>);
	if (!both || both->template get<0U>() != 5 || both->template get<1U>() != 'x' || *both->template get<2U>() != 8 || !both->template get<2U>().cleanup())
		return 31;
	int left = 0;
	int right = 0;
	auto set = [&right](void) noexcept -> ca::result<void> {
		right = 2;
		return {};
	};
	auto nothing = ca::parallel::invoke(place, [&left](void) noexcept { left = 1; }, set);
	static_assert(ca::is_same<decltype(nothing), ca::result<void>>);
	if (!nothing || left != 1 || right != 2)
		return 32;
	auto failed = ca::parallel::invoke(place,
		[](void) noexcept { return ca::unique<int>::make(8); },
		[](void) noexcept -> ca::result<int> { return ca::trace::fail(ca::errc::no_entry, "second"); });
	return !failed && failed.error() == ca::errc::no_entry && ca::trace::of(failed.error()).frames()[0].message() == ca::sv::str{"second"} ? 0 : 33;
}

[[nodiscard]] static auto tree(pool_type& pool, const int depth) noexcept -> ca::result<int> {
	if (depth == 0)
		return 1;
	auto halves = ca::parallel::invoke(pool,
		[&pool, depth](void) noexcept { return tree(pool, depth - 1); },
		[&pool, depth](void) noexcept { return tree(pool, depth - 1); });
	if (!halves)
		return halves.propagate();
	return halves->get<0U>() + halves->get<1U>();
}

static auto busy_pool(void) noexcept -> int {
	auto pool = pool_type::make(1U);
	if (!pool)
		return 41;
	ca::latch started{1U};
	ca::latch go{1U};
	auto blocking = pool->start([&started, &go](void) noexcept {
		started.count_down();
		go.wait();
	});
	if (!blocking)
		return 42;
	started.wait();
	ca::atomic<int> parts{0};
	auto alone = ca::parallel::for_range(*pool, 0U, 100U, [&parts](const ca::usz first, const ca::usz last) noexcept { parts.fetch_add(static_cast<int>(last - first)); });
	if (!alone || parts.load() != 100 || pool->queued() != 0U)
		return 43;
	go.count_down();
	auto inside = pool->start([&pool](void) noexcept { return tree(*pool, 6); });
	if (!blocking->join() || !inside)
		return 44;
	auto leaves = inside->join();
	return leaves && *leaves == 64 && pool->cleanup() ? 0 : 45;
}

static auto contended(void) noexcept -> int {
	auto pool = pool_type::make(3U);
	if (!pool)
		return 51;
	auto ran = ca::threads::scope([&pool](ca::thread_scope<>& threads) noexcept {
		for (int t = 0; t < 3; ++t)
			threads.start([&pool](void) noexcept -> ca::result<void> {
				for (int round = 0; round < 300; ++round) {
					ca::atomic<ca::usz> sum{0U};
					auto swept = ca::parallel::for_range(*pool, 0U, 64U, [&sum](const ca::usz first, const ca::usz last) noexcept { sum.fetch_add(last - first); });
					if (!swept || sum.load() != 64U)
						return ca::failure{ca::errc::io_error};
					if (auto leaves = tree(*pool, 3); !leaves || *leaves != 8)
						return ca::failure{ca::errc::busy};
				}
				return {};
			}).raise();
	});
	return ran && pool->cleanup() ? 0 : 52;
}

template <typename P>
static auto all(P& place) noexcept -> int {
	for (auto* const part : {&ranges<P>, &elements<P>, &failures<P>, &invoking<P>})
		if (const int status = part(place); status != 0)
			return status;
	return 0;
}

auto main(void) -> int {
	if (const int status = all(ca::threads::inlined); status != 0)
		return 100 + status;
	for (const ca::usz threads : {ca::usz{1U}, ca::usz{4U}, ca::usz{140U}}) {
		auto pool = pool_type::make(threads);
		if (!pool)
			return 101;
		if (const int status = all(*pool); status != 0)
			return status;
		if (!pool->cleanup())
			return 102;
	}
	pool_type none{};
	auto range = ca::parallel::for_range(none, 0U, 3U, [](ca::usz, ca::usz) noexcept {});
	auto sum = ca::parallel::reduce(none, cells, 0, [](const int a, int&) noexcept { return a; }, [](const int a, int) noexcept { return a; });
	auto calls = ca::parallel::invoke(none, [](void) noexcept {});
	if (range || sum || calls || range.error() != ca::errc::invalid_argument || sum.error() != ca::errc::invalid_argument || calls.error() != ca::errc::invalid_argument)
		return 103;
	for (auto* const part : {&busy_pool, &contended})
		if (const int status = part(); status != 0)
			return status;
	return 0;
}
