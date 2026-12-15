// expect: exit 0
// link: freestanding
// shared: foreign_user dl/foreign_user.cpp -lc
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/thread/thread.hpp"
#include "5-collections/format/format.hpp"
#include "5-collections/trace/report.hpp"
#include "6-resources/dl/foreign_call.hpp"
#include "6-resources/dl/foreign_callable.hpp"
#include "6-resources/dl/foreign_library.hpp"

static int outcome = -1;
static int other = -1;

static auto load(void*) -> void {
	if (ca::dl::foreign_callable()) {
		outcome = 1;
		return;
	}
	auto user = ca::dl::foreign_library::make(CA_TEST_LIBRARIES "/libforeign_user.so");
	if (!user) {
		outcome = 2;
		return;
	}
	const auto thread = user->find_as<long(long)>("foreign_thread");
	const auto calls = user->find_as<int(void)>("foreign_calls");
	if (!ca::dl::foreign_callable() || !thread || !calls || ca::dl::foreign_call(*thread, 3) != 7 || ca::dl::foreign_call(*calls) != 1) {
		outcome = 3;
		return;
	}
	outcome = user->cleanup() ? 0 : 4;
}

static auto refused(const ca::sv::str text) noexcept -> bool {
	auto loaded = ca::dl::foreign_library::make("libm.so.6");
	if (loaded)
		return false;
	ca::report<>& report = loaded.error();
	auto printed = ca::format("{}", report);
	const bool matches = report.error() == ca::errc::not_permitted && printed && printed->view().contains(text);
	if (printed)
		static_cast<void>(printed->cleanup());
	return report.cleanup() && matches;
}

static auto probe(void*) -> void {
	other = ca::dl::foreign_callable() ? 1 : refused("the thread that loaded the first one") ? 0 : 2;
}

auto main(void) -> int {
	auto loader = ca::sys::thread::make(&load, nullptr);
	if (!loader)
		return 1;
	if (!loader->join() || outcome != 0)
		return 10 + outcome;
	if (ca::dl::foreign_callable() || !refused("which has ended"))
		return 2;
	for (int i = 0; i < 4; ++i) {
		auto prober = ca::sys::thread::make(&probe, nullptr);
		if (!prober || !prober->join() || other != 0)
			return 20 + other;
	}
	return 0;
}
