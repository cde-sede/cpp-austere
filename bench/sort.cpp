// Benchmarks for the ordering methods of the sequences (sort, select, lower_bound) and
// ca::stable_sort; -DUSE_STD runs the same cases on <algorithm>.

#include "measure.hpp"

#ifdef USE_STD
#include <algorithm>

template <typename T, typename F>
static auto sort_all(T* const data, const size_t size, F less) -> void { std::sort(data, data + size, less); }
template <typename T, typename F>
static auto stable_sort_all(T* const data, const size_t size, F less) -> void { std::stable_sort(data, data + size, less); }
template <typename T>
static auto select_at(T* const data, const size_t size, const size_t index) -> T { std::nth_element(data, data + index, data + size); return data[index]; }
template <typename T>
static auto lower_bound_of(const T* const data, const size_t size, const T& value) -> size_t { return static_cast<size_t>(std::lower_bound(data, data + size, value) - data); }
#else
#include "2-vocabulary/borrowed_slice.hpp"
#include "5-collections/array/stable_sort.hpp"

template <typename T, typename F>
static auto sort_all(T* const data, const size_t size, F less) -> void { ca::borrowed_slice<T>{data, size}.sort(less); }
template <typename T, typename F>
static auto stable_sort_all(T* const data, const size_t size, F less) -> void { if (!ca::stable_sort(ca::borrowed_slice<T>{data, size}, less)) __builtin_trap(); }
template <typename T>
static auto select_at(T* const data, const size_t size, const size_t index) -> T { return ca::borrowed_slice<T>{data, size}.select(index); }
template <typename T>
static auto lower_bound_of(const T* const data, const size_t size, const T& value) -> size_t { return ca::borrowed_slice<const T>{data, size}.lower_bound(value); }
#endif


// -- CASES ------------------------------------------------------------------

static const size_t N = 1000000;

struct record {
	uint64_t key;
	uint64_t payload[3];
};

static int ints[N];
static int source[N];
static record records[N];

static auto scrambled(const size_t i) -> int {
	return static_cast<int>((static_cast<uint32_t>(i) * 2654435761U) >> 4U);
}

static auto int_less(const int a, const int b) -> bool {
	return a < b;
}

template <typename G>
NI static auto sort_ints(G generate) -> void {
	for (size_t i = 0; i < N; ++i)
		ints[i] = generate(i);
	sort_all(ints, N, int_less);
	sink = static_cast<uint64_t>(ints[N / 2]);
}

template <typename G>
NI static auto stable_sort_ints(G generate) -> void {
	for (size_t i = 0; i < N; ++i)
		ints[i] = generate(i);
	stable_sort_all(ints, N, int_less);
	sink = static_cast<uint64_t>(ints[N / 2]);
}

NI static auto fill_records(const uint32_t keys) -> void {
	for (size_t i = 0; i < N; ++i)
		records[i] = record{static_cast<uint64_t>(static_cast<uint32_t>(scrambled(i)) % keys), {i, i, i}};
}

NI static auto sort_records(void) -> void {
	fill_records(0x7FFFFFFFU);
	sort_all(records, N, [](const record& a, const record& b) { return a.key < b.key; });
	sink = records[N / 2].key;
}

NI static auto stable_sort_records(void) -> void {
	fill_records(1000U);
	stable_sort_all(records, N, [](const record& a, const record& b) { return a.key < b.key; });
	sink = records[N / 2].payload[0];
}

NI static auto select_median(void) -> void {
	uint64_t sum = 0;
	for (int round = 0; round < 10; ++round) {
		for (size_t i = 0; i < N; ++i)
			ints[i] = scrambled(i + static_cast<size_t>(round));
		sum += static_cast<uint64_t>(select_at(ints, N, N / 2));
	}
	sink = sum;
}

NI static auto lookups(void) -> void {
	uint64_t sum = 0;
	for (size_t i = 0; i < N; ++i)
		sum += lower_bound_of(source, N, scrambled(i));
	sink = sum;
}


// -- MAIN -------------------------------------------------------------------

auto main(void) -> int {
	if (!open_counters())
		return 1;
	section("sort");
	bench("sort 1e6 scrambled ints", [] { sort_ints(scrambled); });
	bench("sort 1e6 ints already sorted", [] { sort_ints([](const size_t i) { return static_cast<int>(i); }); });
	bench("sort 1e6 ints in descending order", [] { sort_ints([](const size_t i) { return -static_cast<int>(i); }); });
	bench("sort 1e6 ints of 16 distinct values", "runs of equal elements are skipped, not sorted again", [] { sort_ints([](const size_t i) { return scrambled(i) % 16; }); });
	bench("sort 1e6 ints, a sorted half then a scrambled one", [] { sort_ints([](const size_t i) { return i < N / 2 ? static_cast<int>(i) : scrambled(i); }); });
	bench("sort 1e6 records of 32 bytes by a u64 key", sort_records);
	section("stable_sort");
	bench("stable_sort 1e6 scrambled ints", [] { stable_sort_ints(scrambled); });
	bench("stable_sort 1e6 ints already sorted", "one comparison per pair of runs", [] { stable_sort_ints([](const size_t i) { return static_cast<int>(i); }); });
	bench("stable_sort 1e6 records of 32 bytes, 1000 distinct keys", "scratch for half the elements; the baseline takes room for all", stable_sort_records);
	section("search");
	bench("select the median of 1e6 scrambled ints, 10 times", select_median);
	for (size_t i = 0; i < N; ++i)
		source[i] = scrambled(i);
	sort_all(source, N, int_less);
	bench("lower_bound of 1e6 keys among 1e6 sorted ints", lookups);
	return 0;
}
