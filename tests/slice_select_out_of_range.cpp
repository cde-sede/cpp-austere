// expect: trap
#include "2-vocabulary/borrowed_slice.hpp"

auto main(void) -> int {
	int values[3] = {3, 1, 2};
	ca::borrowed_slice<int> all{values};
	return all.select(static_cast<ca::usz>(values[0])) == 3 ? 0 : 1;
}
