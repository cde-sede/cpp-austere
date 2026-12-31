// expect: exit 0
// link: both
#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/debug/trap.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "6-resources/parallel/sort.hpp"
#include "6-resources/thread/inlined.hpp"
#include "6-resources/thread/thread_pool.hpp"

static int values[300000];

static auto fill(const ca::usz size, const int pattern) noexcept -> ca::u64 {

	ca::u32 state = static_cast<ca::u32>(size) + static_cast<ca::u32>(pattern);
	ca::u64 sum = 0U;
	for (ca::usz i = 0U; i < size; ++i) {
		state = state * 1664525U + 1013904223U;
		const int random = static_cast<int>(state >> 4U);
		const int index = static_cast<int>(i);
		values[i] = pattern == 0 ? random : pattern == 1 ? index : pattern == 2 ? -index : pattern == 3 ? random % 3 : 7;
		     sum += static_cast<ca::u64>(static_cast<ca::u32>(values[i]));
	}
	return sum;
}

template <typename P>
static auto sorts(P& place) noexcept -> int {
	for (const ca::usz size : {ca::usz{0U}, ca::usz{1U}, ca::usz{100U}, ca::usz{5000U}, ca::usz{300000U}})
		for (int pattern = 0; pattern < 5; ++pattern) {
			ca::u64 sum = fill(size, pattern);
			ca::borrowed_slice<int> all{values, size};
			if (!ca::parallel::sort(place, all))
				return 1;
			for (ca::usz i = 0U; i < size; ++i)
				sum -= static_cast<ca::u64>(static_cast<ca::u32>(values[i]));
			if (!all.is_sorted() || sum != 0U)
				return 2;
		}
	static_cast<void>(fill(300000U, 0));
	ca::atomic<ca::u64> calls{0U};
	if (!ca::parallel::sort(place, values, [&calls](const int a, const int b) noexcept {
			calls.fetch_add(1U);
			return a > b;
		}))
		return 3;
	for (ca::usz i = 1U; i < 300000U; ++i) {
		if (values[i] > values[i - 1U])
			return 4;
	}
	return calls.load() > 300000U ? 0 : 5;
}

auto main(void) -> int {
	if (const int failed = sorts(ca::threads::inlined); failed != 0)
		return failed;
	auto pool = ca::thread_pool<>::make(4U);
	if (!pool)
		return 10;
	if (const int failed = sorts(*pool); failed != 0)
		return 20 + failed;

	ca::dynamic_array<ca::u64> grown{};
	for (ca::u64 i = 0U; i < 50000U; ++i) {
		if (!grown.append((i * 2654435761U) % 50000U))
			return 30;
	}
	if (!ca::parallel::sort(*pool, grown) || !grown.is_sorted() || grown[0] != 0U || !grown.cleanup())
		return 31;

	static_cast<void>(fill(300000U, 0));
	const auto trapped = ca::parallel::sort(*pool, values, [](const int a, const int b) noexcept {
		if (a == values[150000])
			ca::trap();
		return a < b;
	});
	if (trapped)
		return 32;
	return pool->cleanup() ? 0 : 33;
}
