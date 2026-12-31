// Benchmarks for ca::priority_queue; -DUSE_STD runs the same cases on std::priority_queue.

#include "measure.hpp"

#ifdef USE_STD
#include <queue>
#include <utility>
#include <vector>

template <typename T>
struct pq {
	std::priority_queue<T> q;
	auto push(T x) -> bool { q.push(std::move(x)); return true; }
	auto pop(void) -> T { T x = q.top(); q.pop(); return x; }
	auto top(void) const -> const T& { return q.top(); }
	auto replace_top(T x) -> T { q.push(std::move(x)); T out = q.top(); q.pop(); return out; }
	auto fill(const T* const data, const size_t size) -> bool { q = std::priority_queue<T>(data, data + size); return true; }
	auto size(void) const -> size_t { return q.size(); }
	auto cleanup(void) -> bool { q = std::priority_queue<T>(); return true; }
};
#else
#include "5-collections/array/priority_queue.hpp"

template <typename T>
struct pq {
	ca::priority_queue<T> q;
	auto push(T x) -> bool { return static_cast<bool>(q.push(ca::move(x))); }
	auto pop(void) -> T { auto x = q.pop(); if (!x) __builtin_trap(); return ca::move(*x); }
	auto top(void) const -> const T& { return *q.items().data(); }
	auto replace_top(T x) -> T { return q.replace_top(ca::move(x)); }
	auto fill(const T* const data, const size_t size) -> bool {
		ca::dynamic_array<T> items;
		if (!items.extend(ca::borrowed_slice<const T>{data, size}))
			return false;
		q = ca::priority_queue<T>::from(ca::move(items));
		return true;
	}
	auto size(void) const -> size_t { return q.size(); }
	auto cleanup(void) -> bool { return static_cast<bool>(q.cleanup()); }
};
#endif

#define CHECK(x) do { if (!(x)) __builtin_trap(); } while (0)


// -- CASES ------------------------------------------------------------------

static const int N = 1000000;

struct event {
	uint64_t at;
	uint64_t payload[3];
	auto operator<(const event& other) const -> bool { return at < other.at; }
};

static int source[N];

static auto scrambled(const int i) -> int {
	return static_cast<int>((static_cast<uint32_t>(i) * 2654435761U) >> 4U);
}

NI static auto push_all(void) -> void {
	pq<int> q;
	for (int i = 0; i < N; ++i)
		CHECK(q.push(scrambled(i)));
	sink = static_cast<uint64_t>(q.top());
	CHECK(q.cleanup());
}

NI static auto push_ascending(void) -> void {
	pq<int> q;
	for (int i = 0; i < N; ++i)
		CHECK(q.push(i));
	sink = static_cast<uint64_t>(q.top());
	CHECK(q.cleanup());
}

NI static auto build_pop_all(void) -> void {
	pq<int> q;
	CHECK(q.fill(source, N));
	uint64_t sum = 0;
	for (int i = 0; i < N; ++i)
		sum += static_cast<uint64_t>(q.pop()) * static_cast<uint64_t>(i & 1);
	sink = sum;
	CHECK(q.cleanup());
}

NI static auto churn(void) -> void {
	pq<int> q;
	for (int i = 0; i < 1000; ++i)
		CHECK(q.push(scrambled(i)));
	uint64_t sum = 0;
	for (int i = 0; i < N * 5; ++i) {
		sum += static_cast<uint64_t>(q.pop());
		CHECK(q.push(scrambled(i + 1000)));
	}
	sink = sum;
	CHECK(q.cleanup());
}

NI static auto keep_smallest(void) -> void {
	pq<int> q;
	for (int i = 0; i < 100; ++i)
		CHECK(q.push(scrambled(i)));
	uint64_t sum = 0;
	for (int i = 100; i < N * 5; ++i)
		sum += static_cast<uint64_t>(q.replace_top(scrambled(i)));
	sink = sum + static_cast<uint64_t>(q.top());
	CHECK(q.cleanup());
}

NI static auto events(void) -> void {
	pq<event> q;
	for (int i = 0; i < N; ++i)
		CHECK(q.push(event{static_cast<uint64_t>(scrambled(i)), {1, 2, 3}}));
	uint64_t sum = 0;
	for (int i = 0; i < N; ++i)
		sum += q.pop().at & 1U;
	sink = sum;
	CHECK(q.cleanup());
}


// -- MAIN -------------------------------------------------------------------

auto main(void) -> int {
	if (!open_counters())
		return 1;
	for (int i = 0; i < N; ++i)
		source[i] = scrambled(i);
	bench("push 1e6 scrambled ints", push_all);
	bench("push 1e6 ints in ascending order", "each one climbs to the top", push_ascending);
	bench("heap of 1e6 ints built at once, then all popped", build_pop_all);
	bench("pop then push, 5e6 times in a heap of 1000", churn);
	bench("the 100 smallest of 5e6 ints: push and pop each", "replace_top sinks once where the baseline climbs then sinks", keep_smallest);
	bench("push then pop 1e6 events of 32 bytes", events);
	return 0;
}
