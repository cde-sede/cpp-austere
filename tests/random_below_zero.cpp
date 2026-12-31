// expect: trap
#include "2-vocabulary/random/generator.hpp"

auto main(int argc, char**) -> int {
	ca::random::generator generator{1U};
	return static_cast<int>(generator.below(static_cast<ca::u64>(argc - 1)));
}
