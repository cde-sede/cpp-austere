// expect: trap
// link: both
#include "1-primitives/utility/move.hpp"
#include "6-resources/process/child.hpp"
#include "6-resources/process/command.hpp"

auto main(void) -> int {
	auto program = ca::process::command::make("true");
	if (!program)
		return 1;
	auto child = program->spawn();
	if (!child || !child->wait())
		return 2;
	*child = ca::process::child{};
	return 0;
}
