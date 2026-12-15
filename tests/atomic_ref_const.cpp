// expect: error constraints not satisfied|constraint|template constraint failure
// ca::atomic_ref of a const object is rejected: every operation but load writes it.
#include "1-primitives/atomic/atomic_ref.hpp"

static const int frozen = 3;

auto main(void) -> int {
	const ca::atomic_ref<const int> word{frozen};
	return word.load();
}
