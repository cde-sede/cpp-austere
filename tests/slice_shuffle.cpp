// expect: exit 0
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/random/generator.hpp"
#include "5-collections/array/array.hpp"
#include "5-collections/array/dynamic_array.hpp"

constexpr auto permutes(void) noexcept -> bool {

	ca::random::generator generator{11U};
	ca::array<int, 50U> values{};
	for (int i = 0; i < 50; ++i)
		values[static_cast<ca::usz>(i)] = i;
	values.shuffle(generator);
	ca::usz moved = 0U;
	bool seen[50] = {};
	for (ca::usz i = 0U; i < 50U; ++i) {
		 moved += values[i] != static_cast<int>(i) ? 1U : 0U;
		if (seen[values[i]])
			return false;
		seen[values[i]] = true;
	}
	if (moved < 40U)
		return false;

	ca::random::generator again{11U};
	ca::array<int, 50U> twin{};
	for (int i = 0; i < 50; ++i)
		twin[static_cast<ca::usz>(i)] = i;
	twin.shuffle(again);
	if (!(twin.view() == values.view()))
		return false;

	const auto picked = values.sample(generator, 5U);
	if (picked.size() != 5U || picked.data() != values.data() || values.sample(generator, 80U).size() != 50U)
		return false;
	int total = 0;
	for (const int value : values)
		total += value;
	ca::array<int, 0U> none{};
	ca::array one{7};
	none.shuffle(generator);
	one.shuffle(generator);
	const ca::array<int, 3U> fixed{4, 5, 6};
	const int chosen = fixed.choice(generator).value_or(0);
	return total == 1225 && !none.choice(generator) && none.sample(generator, 3U).empty() && one.choice(generator).value_or(0) == 7
		&& one.sample(generator, 1U).size() == 1U && chosen >= 4 && chosen <= 6;
}

static_assert(permutes());

struct counter final {
	ca::u64 calls;
	auto below(const ca::u64 bound) noexcept -> ca::u64 {
		++calls;
		return bound - 1U;
	}
};

auto main(void) -> int {
	ca::random::generator generator{3U};
	ca::usz orders[6] = {};
	for (int round = 0; round < 60000; ++round) {
		int values[3] = {0, 1, 2};
		ca::borrowed_slice<int> all{values};
		all.shuffle(generator);
		++orders[values[0] * 2 + (values[1] > values[2] ? 1 : 0)];
	}
	for (const ca::usz count : orders) {
		if (count < 9500U || count > 10500U)
			return 1;
	}
	ca::usz firsts[5] = {};
	ca::usz chosen[5] = {};
	for (int round = 0; round < 50000; ++round) {
		int values[5] = {0, 1, 2, 3, 4};
		ca::borrowed_slice<int> all{values};
		const auto pair = all.sample(generator, 2U);
		if (pair[0] == pair[1])
			return 2;
		++firsts[pair[0]];
		++chosen[all.choice(generator).value_or(0)];
	}
	for (ca::usz i = 0U; i < 5U; ++i) {
		if (firsts[i] < 9500U || firsts[i] > 10500U || chosen[i] < 9500U || chosen[i] > 10500U)
			return 3;
	}

	counter fixed{0U};
	ca::dynamic_array<int> grown{};
	if (!grown.extend({1, 2, 3, 4}))
		return 4;
	grown.shuffle(fixed);
	if (fixed.calls != 3U || grown[0] != 1 || grown[3] != 4)
		return 5;
	if (grown.sample(fixed, 2U).size() != 2U || grown[0] != 4 || grown[1] != 1 || fixed.calls != 5U)
		return 6;
	return grown.cleanup() ? 0 : 7;
}
