// expect: trap
#include "6-resources/thread/start.hpp"

auto main(void) -> int {
	auto first = ca::threads::start([](void) noexcept {});
	if (!first)
		return 1;
	*first = ca::thread<void>{};
	return 0;
}
