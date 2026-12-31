// expect: exit 0
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "5-collections/array/array.hpp"
#include "5-collections/array/dynamic_array.hpp"

constexpr auto small(void) noexcept -> bool {

	ca::array values{5, 3, 9, 1, 3, 7, 0, 3};
	if (values.is_sorted())
		return false;
	values.sort();
	const int ascending[8] = {0, 1, 3, 3, 3, 5, 7, 9};
	if (!values.is_sorted() || !(values.view() == ca::borrowed_slice{ascending}))
		return false;
	values.sort([](const int a, const int b) noexcept { return a > b; });
	return values[0] == 9 && values[7] == 0 && !values.is_sorted()
		&& values.is_sorted([](const int a, const int b) noexcept { return a > b; });
}

static_assert(small());

constexpr auto large(const ca::usz size, const ca::u32 modulus) noexcept -> bool {

	int values[600]{};
	ca::u32 state = 12345U;
	ca::u64 sum = 0U;
	for (ca::usz i = 0U; i < size; ++i) {
		    state = state * 1664525U + 1013904223U;
		values[i] = static_cast<int>((state >> 8U) % modulus);
		     sum += static_cast<ca::u64>(values[i]);
	}
	ca::borrowed_slice<int> all{values, size};
	all.sort();
	for (ca::usz i = 0U; i < size; ++i)
		sum -= static_cast<ca::u64>(values[i]);
	return all.is_sorted() && sum == 0U;
}

static_assert(large(600U, 1000000U) && large(600U, 3U) && large(25U, 100U) && large(129U, 1U) && large(0U, 2U) && large(1U, 2U));

struct boxed final {
	int key;
	int tag;
	boxed(void) noexcept = default;
	boxed(const int k, const int t) noexcept : key{k}, tag{t} {}
	boxed(const boxed&) = delete;
	boxed(boxed&& other) noexcept : key{other.key}, tag{other.tag} { other.key = -1; }
	auto operator=(const boxed&) -> boxed& = delete;
	auto operator=(boxed&& other) noexcept -> boxed& {
		key = other.key;
		tag = other.tag;
		if (this != &other)
			other.key = -1;
		return *this;
	}
};

static auto patterns(void) noexcept -> int {

	static int values[100000];
	const ca::usz size = sizeof(values) / sizeof(values[0]);
	ca::borrowed_slice<int> all{values};
	for (int pattern = 0; pattern < 7; ++pattern) {
		ca::u32 state = 99U;
		ca::u64 sum = 0U;
		for (ca::usz i = 0U; i < size; ++i) {
			state = state * 1664525U + 1013904223U;
			const int random = static_cast<int>(state >> 4U);
			const int index = static_cast<int>(i);
			values[i] = pattern == 0 ? random : pattern == 1 ? index : pattern == 2 ? -index : pattern == 3 ? random % 4
				: pattern == 4 ? (index < 50000 ? index : 100000 - index) : pattern == 5 ? index % 1000 : (index * 7919) % 100003;
			sum += static_cast<ca::u64>(static_cast<ca::u32>(values[i]));
		}
		all.sort();
		for (ca::usz i = 0U; i < size; ++i)
			sum -= static_cast<ca::u64>(static_cast<ca::u32>(values[i]));
		if (!all.is_sorted() || sum != 0U)
			return pattern + 1;
	}
	return 0;
}

auto main(void) -> int {
	if (const int failed = patterns(); failed != 0)
		return failed;

	boxed boxes[300];
	ca::u32 state = 7U;
	for (int i = 0; i < 300; ++i) {
		   state = state * 1664525U + 1013904223U;
		boxes[i] = boxed{static_cast<int>((state >> 8U) % 50U), i};
	}
	ca::borrowed_slice<boxed> all{boxes};
	all.sort([](const boxed& a, const boxed& b) noexcept { return a.key < b.key; });
	bool seen[300]{};
	for (int i = 0; i < 300; ++i) {
		if (boxes[i].key < 0 || (i != 0 && boxes[i].key < boxes[i - 1].key) || seen[boxes[i].tag])
			return 10;
		seen[boxes[i].tag] = true;
	}

	ca::dynamic_array<int> grown{};
	if (!grown.extend({4, 2, 8, 6}))
		return 11;
	grown.sort();
	if (grown[0] != 2 || grown[3] != 8)
		return 12;
	grown.view().suffix(3U).sort([](const int a, const int b) noexcept { return a > b; });
	return grown[0] == 2 && grown[1] == 8 && grown[3] == 4 && grown.cleanup() ? 0 : 13;
}
