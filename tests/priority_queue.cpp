// expect: exit 0
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/is_trivially_relocatable.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "4-lifecycle/is_cleanable.hpp"
#include "4-lifecycle/is_clonable.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/array/priority_queue.hpp"
#include "5-collections/string/str.hpp"

using smallest_first = ca::priority_queue<int, ca::heap, decltype([](const int a, const int b) noexcept { return a > b; })>;

static_assert(sizeof(ca::priority_queue<int>) == sizeof(ca::dynamic_array<int>) && sizeof(smallest_first) == sizeof(ca::dynamic_array<int>));
static_assert(ca::is_trivially_relocatable<ca::priority_queue<int>> && ca::is_cleanable<ca::priority_queue<int>> && ca::is_clonable<ca::priority_queue<int>>);

template <typename Q>
static auto is_heap(const Q& queue) noexcept -> bool {

	const auto items = queue.items();
	for (ca::usz i = 1U; i < items.size(); ++i) {
		if (queue.order()(items[(i - 1U) / 2U], items[i]))
			return false;
	}
	return true;
}

static auto ordered(void) noexcept -> int {

	ca::priority_queue<int> queue{};
	if (queue.top() || queue.pop() || !queue.empty() || queue.replace_top(5) != 5)
		return 1;
	ca::u32 state = 2024U;
	int greatest = -1;
	for (int i = 0; i < 1000; ++i) {
		state = state * 1664525U + 1013904223U;
		const int value = static_cast<int>((state >> 8U) % 500U);
		if (!queue.push(value))
			return 2;
		greatest = value > greatest ? value : greatest;
		if (queue.top().value_or(-1) != greatest || !is_heap(queue))
			return 3;
	}
	if (queue.size() != 1000U)
		return 4;
	int previous = 500;
	for (int i = 0; i < 1000; ++i) {
		const auto taken = queue.pop();
		if (!taken || *taken > previous || !is_heap(queue))
			return 5;
		previous = *taken;
	}
	return queue.empty() && !queue.pop() && queue.cleanup() ? 0 : 6;
}

static auto bulk(void) noexcept -> int {

	ca::dynamic_array<int> values{};
	for (int i = 0; i < 100; ++i) {
		if (!values.append((i * 37) % 101))
			return 10;
	}
	auto queue = ca::priority_queue<int>::from(ca::move(values));
	if (!values.empty() || queue.size() != 100U || !is_heap(queue) || queue.top().value_or(0) != 100)
		return 11;
	const int few[3] = {500, -4, 77};
	if (!queue.extend(few) || !is_heap(queue) || queue.top().value_or(0) != 500 || queue.size() != 103U)
		return 12;
	int many[300]{};
	for (int i = 0; i < 300; ++i)
		many[i] = 1000 + (i * 7) % 300;
	if (!queue.extend(many) || !is_heap(queue) || queue.top().value_or(0) != 1299 || queue.size() != 403U)
		return 13;
	if (queue.replace_top(2000) != 2000 || queue.replace_top(-100) != 1299 || queue.size() != 403U || !is_heap(queue))
		return 14;

	auto copy = queue.clone();
	if (!copy || copy->size() != 403U || !queue.clear() || !queue.empty() || queue.capacity() < 403U)
		return 15;
	ca::dynamic_array<int> sorted = ca::move(*copy).into_sorted();
	if (!copy->empty() || sorted.size() != 403U || !sorted.is_sorted() || sorted[0] != -100 || sorted[402] != 1298)
		return 16;
	if (!queue.push(3) || !queue.push(9))
		return 17;
	ca::dynamic_array<int> raw = ca::move(queue).into_array();
	if (raw.size() != 2U || raw[0] != 9 || !queue.empty())
		return 18;
	queue = ca::priority_queue<int>::from(ca::move(raw));
	if (queue.pop().value_or(0) != 9 || queue.pop().value_or(0) != 3 || !queue.shrink() || queue.capacity() != 0U)
		return 19;
	return sorted.cleanup() && queue.cleanup() && copy->cleanup() ? 0 : 20;
}

struct job final {
	int priority;
	ca::str name;
	auto cleanup(void) noexcept -> ca::result<void> {
		return name.cleanup();
	}
};

static auto owning(void) noexcept -> int {

	smallest_first deadlines{};
	for (const int value : {30, 10, 20, 10, 40}) {
		if (!deadlines.push(value))
			return 30;
	}
	if (deadlines.pop().value_or(0) != 10 || deadlines.pop().value_or(0) != 10 || deadlines.top().value_or(0) != 20)
		return 31;
	if (deadlines.replace_top(25) != 20 || deadlines.replace_top(5) != 5 || deadlines.top().value_or(0) != 25 || !deadlines.cleanup())
		return 32;

	auto by_priority = [](const job& a, const job& b) noexcept { return a.priority < b.priority; };
	ca::priority_queue<job, ca::heap, decltype(by_priority)> jobs{ca::heap{}, by_priority};
	const char* const names[5] = {"index", "compress", "a long name that does not fit inline, on the heap", "send", "sleep"};
	for (int i = 0; i < 5; ++i) {
		auto name = ca::str::make(names[i]);
		if (!name || !jobs.emplace((i * 3) % 5, ca::move(*name)))
			return 33;
	}
	auto first = jobs.pop();
	if (!first || first->priority != 4 || !(first->name == "send") || !first->cleanup())
		return 34;
	auto second = jobs.pop();
	if (!second || second->priority != 3 || !(second->name == "compress") || !second->cleanup())
		return 35;
	return jobs.size() == 3U && jobs.cleanup() && jobs.empty() ? 0 : 36;
}

auto main(void) -> int {
	if (const int failed = ordered(); failed != 0)
		return failed;
	if (const int failed = bulk(); failed != 0)
		return failed;
	return owning();
}
