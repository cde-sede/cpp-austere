// expect: exit 0
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "5-collections/array/array.hpp"

constexpr auto bounds(void) noexcept -> bool {

	const ca::array values{1, 3, 3, 3, 6, 8, 8, 11};
	const ca::array<int, 0U> none{};
	return values.lower_bound(3) == 1U && values.upper_bound(3) == 4U && values.lower_bound(0) == 0U
		&& values.upper_bound(0) == 0U && values.lower_bound(12) == 8U && values.upper_bound(11) == 8U
		&& values.lower_bound(7) == 5U && values.upper_bound(7) == 5U
		&& values.binary_search(3).value_or(9U) == 1U && values.binary_search(11).value_or(9U) == 7U
		&& values.binary_search(1).value_or(9U) == 0U && !values.binary_search(7) && !values.binary_search(12)
		&& !values.binary_search(0) && none.lower_bound(1) == 0U && !none.binary_search(1)
		&& values.partition_point([](const int v) noexcept { return v < 8; }) == 5U
		&& values.partition_point([](const int) noexcept { return true; }) == 8U
		&& values.partition_point([](const int) noexcept { return false; }) == 0U;
}

static_assert(bounds());

constexpr auto every_size(void) noexcept -> bool {

	int values[40]{};
	for (int i = 0; i < 40; ++i)
		values[i] = 2 * i;
	for (ca::usz size = 0U; size <= 40U; ++size) {
		const ca::borrowed_slice<const int> all{values, size};
		for (int key = -1; key <= 80; ++key) {
			const ca::usz expected = key <= 0 ? 0U : static_cast<ca::usz>(key + 1) / 2U < size ? static_cast<ca::usz>(key + 1) / 2U : size;
			if (all.lower_bound(key) != expected)
				return false;
			const bool present = key >= 0 && key % 2 == 0 && static_cast<ca::usz>(key / 2) < size;
			if (all.binary_search(key).has_value() != present)
				return false;
		}
	}
	return true;
}

static_assert(every_size());

constexpr auto selection(const ca::usz size, const ca::u32 modulus) noexcept -> bool {

	int values[300]{};
	int sorted[300]{};
	ca::u32 state = 4242U;
	for (ca::usz index = 0U; index < size; index += size / 7U + 1U) {
		for (ca::usz i = 0U; i < size; ++i) {
			    state = state * 1664525U + 1013904223U;
			values[i] = static_cast<int>((state >> 8U) % modulus);
			sorted[i] = values[i];
		}
		ca::borrowed_slice<int>{sorted, size}.sort();
		ca::borrowed_slice<int> all{values, size};
		if (all.select(index) != sorted[index] || values[index] != sorted[index])
			return false;
		for (ca::usz i = 0U; i < size; ++i) {
			if (i < index ? values[i] > values[index] : values[i] < values[index])
				return false;
		}
	}
	return true;
}

static_assert(selection(300U, 100000U) && selection(300U, 4U) && selection(200U, 1U) && selection(10U, 5U) && selection(1U, 5U));

constexpr auto reorder(void) noexcept -> bool {

	ca::array values{1, 2, 3, 4, 5, 6, 7};
	values.rotate(2U);
	const int rotated[7] = {3, 4, 5, 6, 7, 1, 2};
	if (!(values.view() == ca::borrowed_slice{rotated}))
		return false;
	values.rotate(7U);
	values.rotate(12U);
	const int back[7] = {1, 2, 3, 4, 5, 6, 7};
	if (!(values.view() == ca::borrowed_slice{back}))
		return false;
	const ca::usz even = values.partition([](const int v) noexcept { return v % 2 == 0; });
	if (even != 3U)
		return false;
	for (ca::usz i = 0U; i < 7U; ++i) {
		if ((values[i] % 2 == 0) != (i < even))
			return false;
	}
	if (values.partition([](const int) noexcept { return true; }) != 7U || values.partition([](const int) noexcept { return false; }) != 0U)
		return false;

	ca::array runs{1, 1, 2, 3, 3, 3, 4, 1, 1};
	const ca::usz distinct = runs.dedup();
	const int firsts[5] = {1, 2, 3, 4, 1};
	if (distinct != 5U || !(runs.prefix(distinct) == ca::borrowed_slice{firsts}))
		return false;
	int total = 0;
	for (const int v : runs)
		total += v;
	ca::array<int, 0U> none{};
	none.rotate(3U);
	none.sort();
	return total == 19 && none.dedup() == 0U && none.partition([](const int) noexcept { return true; }) == 0U;
}

static_assert(reorder());

auto main(void) -> int {
	return bounds() && every_size() && selection(300U, 1000U) && reorder() ? 0 : 1;
}
