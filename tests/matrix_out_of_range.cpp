// expect: trap
#include "ca/matrix.hpp"

static volatile ca::usz row = 2U;

auto main(void) -> int {
	const ca::matrix<int, 2, 3> m{1, 2, 3, 4, 5, 6};
	return m[row, 0U];
}
