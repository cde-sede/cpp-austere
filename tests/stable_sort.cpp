// expect: exit 0
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "5-collections/array/array.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/array/stable_sort.hpp"
#include "5-collections/string/str.hpp"

static int live_blocks = 0;
static int allocations = 0;

struct counting final {
	bool fails;
	auto allocate(const ca::usz size, const ca::usz alignment) const noexcept -> ca::result<ca::allocation> {
		if (fails)
			return ca::failure{ca::errc::out_of_memory};
		++live_blocks;
		++allocations;
		return ca::heap{}.allocate(size, alignment);
	}
	auto deallocate(const ca::allocation block, const ca::usz alignment) const noexcept -> void {
		--live_blocks;
		ca::heap{}.deallocate(block, alignment);
	}
};

struct entry final {
	int key;
	int order;
};

static auto by_key(const entry& a, const entry& b) noexcept -> bool {
	return a.key < b.key;
}

static auto stable_at(const ca::usz size, const ca::u32 keys) noexcept -> bool {

	static entry entries[5000];
	ca::u32 state = static_cast<ca::u32>(size) * 31U + keys;
	for (ca::usz i = 0U; i < size; ++i) {
		     state = state * 1664525U + 1013904223U;
		entries[i] = entry{static_cast<int>((state >> 8U) % keys), static_cast<int>(i)};
	}
	ca::borrowed_slice<entry> all{entries, size};
	if (!ca::stable_sort(counting{false}, all, by_key))
		return false;
	bool seen[5000]{};
	for (ca::usz i = 0U; i < size; ++i) {
		if (seen[entries[i].order])
			return false;
		seen[entries[i].order] = true;
		if (i != 0U && (entries[i].key < entries[i - 1U].key
			|| (entries[i].key == entries[i - 1U].key && entries[i].order < entries[i - 1U].order)))
			return false;
	}
	return live_blocks == 0;
}

auto main(void) -> int {
	for (ca::usz size = 0U; size <= 70U; ++size) {
		if (!stable_at(size, 5U))
			return 1;
	}
	if (!stable_at(5000U, 7U) || !stable_at(4097U, 100000U) || !stable_at(1000U, 1U) || !stable_at(3333U, 2U))
		return 2;

	const int before = allocations;
	ca::array few{3, 1, 2};
	if (!ca::stable_sort(counting{true}, few) || few[0] != 1 || few[2] != 3 || allocations != before)
		return 3;

	int many[40]{};
	for (int i = 0; i < 40; ++i)
		many[i] = 40 - i;
	ca::borrowed_slice<int> view{many};
	const auto failed = ca::stable_sort(counting{true}, view);
	if (failed || failed.error() != ca::errc::out_of_memory || many[0] != 40 || many[39] != 1)
		return 4;
	if (!ca::stable_sort(view) || !view.is_sorted())
		return 5;
	if (!ca::stable_sort(view, [](const int a, const int b) noexcept { return a > b; }) || many[0] != 40)
		return 6;
	if (!ca::stable_sort(view.suffix(20U)) || many[20] != 1 || many[19] != 21)
		return 7;

	ca::dynamic_array<ca::str> words{};
	for (const char* const word : {"pear", "fig", "apple", "kiwi", "plum", "date", "lime", "nut", "melon", "grape", "peach",
		"lemon", "mango", "olive", "quince", "berry", "cherry", "guava", "papaya", "banana"}) {
		auto text = ca::str::make(word);
		if (!text || !words.append(ca::move(*text)))
			return 8;
	}
	if (!ca::stable_sort(words, [](const ca::str& a, const ca::str& b) noexcept { return a.size() < b.size(); }))
		return 9;
	if (!(words[0] == "fig") || !(words[1] == "nut") || !(words[2] == "pear") || !(words[5] == "date") || !(words[19] == "banana"))
		return 10;
	return words.cleanup() ? 0 : 11;
}
