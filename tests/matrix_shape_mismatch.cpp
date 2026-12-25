// expect: error invalid operands|no match for
#include "ca/matrix.hpp"

auto main(void) -> int {
	const ca::matrix<int, 2, 3> m{1, 2, 3, 4, 5, 6};
	return (m * m)[0, 0];
}
