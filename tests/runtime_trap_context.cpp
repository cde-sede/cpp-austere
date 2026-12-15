// expect: exit 0
// link: freestanding
// libca_runtime's traps are ca::trap's: a context takes them. A recursive initialization of a
// function-local static fails the context and leaves the static to initialize again; operator
// new out of memory fails the context with its reason.
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/trace/of.hpp"
#include "4-lifecycle/with.hpp"

static bool recurse = true;
static int made = 0;
static volatile ca::usz huge = ca::usz{1U} << 62U;

static auto value(void) noexcept -> int;

static auto make(void) noexcept -> int {

	++made;
	return recurse ? value() + 1 : 7;
}

static auto value(void) noexcept -> int {
	static const int computed = make();
	return computed;
}

static auto message_of(const ca::result<void>& done) noexcept -> ca::sv::str {
	return ca::trace::of(done.error()).frames()[0].message();
}

auto main(void) -> int {
	auto leave = [](const ca::error*) noexcept {};

	auto recursive = ca::with([](void) noexcept { static_cast<void>(value()); }, leave);
	if (recursive || message_of(recursive) != ca::sv::str{"recursive initialization of a static"} || made != 1)
		return 1;
	recurse = false;
	if (value() != 7 || value() != 7 || made != 2)
		return 2;

	auto exhausted = ca::with([](void) noexcept { ::operator delete(::operator new(huge)); }, leave);
	if (exhausted || message_of(exhausted) != ca::sv::str{"operator new: out of memory"})
		return 3;
	return 0;
}
