// expect: error would outlive the lock
#include "4-lifecycle/sync/guarded.hpp"

auto main(void) -> int {
	ca::guarded<int> value{1};
	return value.with([](int& v) noexcept -> int& { return v; });
}
