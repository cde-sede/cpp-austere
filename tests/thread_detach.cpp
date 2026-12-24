// expect: error keep the thread and join it
#include "6-resources/thread/thread.hpp"

auto main(void) -> int {
	ca::thread<int> thread{};
	thread.detach();
	return 0;
}
