// expect: exit 0
// shared: foreign_user dl/foreign_user.cpp -lc
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/process/sigaction.hpp"
#include "3-system/process/signals.hpp"
#include "5-collections/format/format.hpp"
#include "5-collections/trace/report.hpp"
#include "6-resources/dl/foreign_binding.hpp"
#include "6-resources/dl/foreign_call.hpp"
#include "6-resources/dl/foreign_callable.hpp"
#include "6-resources/dl/foreign_library.hpp"
#include "6-resources/dl/foreign_section.hpp"

struct pair {
	long first;
	long second;
};

static thread_local int own = 7;

static volatile int handled = 0;
static volatile int seen = 0;

static auto handle(const int signal) -> void {
	handled = signal;
	   seen = own;
}

static auto fails_with(const ca::sv::str name, const ca::error expected, const ca::sv::str text) noexcept -> bool {
	auto loaded = ca::dl::foreign_library::make(name);
	if (loaded)
		return false;
	ca::report<>& report = loaded.error();
	auto printed = ca::format("{}", report);
	const bool matches = report.error() == expected && printed && printed->view().contains(text);
	if (printed)
		static_cast<void>(printed->cleanup());
	return report.cleanup() && matches;
}

auto main(void) -> int {
	auto user = ca::dl::foreign_library::make(CA_TEST_LIBRARIES "/libforeign_user.so");
	if (!user)
		return 1;
	if (!user->is_open() || user->native() == nullptr || !ca::dl::foreign_callable())
		return 2;
	const auto started = user->find_as<int(void)>("foreign_started");
	if (!started || ca::dl::foreign_call(*started) != 1)
		return 3;
	const auto calls = user->find_as<int(void)>("foreign_calls");
	if (!calls || ca::dl::foreign_call(*calls) != 1 || ca::dl::foreign_call(*calls) != 2 || own != 7)
		return 4;
	++own;
	const auto sum = user->find_as<long(long, long, long, long, long, long, long, long)>("foreign_sum");
	if (!sum || ca::dl::foreign_call(*sum, 1, 2, 3, 4, 5, 6, 7, 8) != 204 || own != 8)
		return 5;
	const auto mix = user->find_as<double(int, double, float, long)>("foreign_mix");
	if (!mix || ca::dl::foreign_call(*mix, 1, 2.5, 0.5F, 10) != 18.0)
		return 6;
	const auto total = user->find_as<long(int, ...)>("foreign_total");
	if (!total || ca::dl::foreign_call(*total, 9, 1L, 2L, 3L, 4L, 5L, 6L, 7L, 8L, 9L) != 45)
		return 7;
	const auto format = user->find_as<int(char*, unsigned long, int, const char*)>("foreign_format");
	char text[64] = {};
	if (!format || ca::dl::foreign_call(*format, text, sizeof(text), 6, "six") != 10 || ca::sv::str{text} != ca::sv::str{"6:six:1.50"})
		return 8;
	const auto error = user->find_as<int(void)>("foreign_errno");
	if (!error || ca::dl::foreign_call(*error) != 2)
		return 9;
	const auto environment = user->find_as<const char*(const char*)>("foreign_environment");
	if (!environment || ca::dl::foreign_call(*environment, "PATH") == nullptr || ca::dl::foreign_call(*environment, "CA_NO_SUCH_VARIABLE") != nullptr)
		return 10;
	const auto thread = user->find_as<long(long)>("foreign_thread");
	if (!thread || ca::dl::foreign_call(*thread, 20) != 41 || ca::dl::foreign_call(*calls) != 3)
		return 11;
	const auto both = user->find_as<pair(long)>("foreign_pair");
	if (!both)
		return 12;
	const pair made = ca::dl::foreign_call(*both, 5);
	if (made.first != 5 || made.second != 15)
		return 13;
	const auto raise = user->find_as<int(int)>("foreign_raise");
	if (!raise || !ca::sys::sigaction(ca::sys::signals::user1, &handle))
		return 22;
	if (ca::dl::foreign_call(*raise, ca::sys::signals::user1) != 0 || handled != ca::sys::signals::user1 || seen != 8)
		return 23;
	handled = 0;
	auto section = ca::dl::foreign_section::make();
	auto inner = ca::dl::foreign_section::make();
	if (!section.is_open() || ca::dl::foreign_call(*raise, ca::sys::signals::user1) != 0 || ca::dl::foreign_call(*calls) != 4)
		return 24;
	const bool waited = handled == 0;
	if (!inner.cleanup() || inner.is_open() || (handled == 0) != waited || ca::dl::foreign_call(*calls) != 5)
		return 25;
	if (!section.cleanup() || handled != ca::sys::signals::user1 || !section.cleanup())
		return 26;
	if (waited != !ca::dl::impl::foreign_direct())
		return 27;
	if (user->find("foreign_missing") || user->find("ca_no_such_symbol"))
		return 14;

	auto math = ca::dl::foreign_library::make("libm.so.6", ca::dl::foreign_binding::global);
	if (!math)
		return 15;
	const auto power = math->find_as<double(double, double)>("pow");
	if (!power || ca::dl::foreign_call(*power, 2.0, 10.0) != 1024.0)
		return 16;
	if (!math->cleanup() || math->is_open() || math->find("pow"))
		return 17;

	if (!fails_with("libca_test_nothing.so", ca::errc::no_entry, "libca_test_nothing.so"))
		return 18;
	if (!fails_with("/proc/self/status", ca::errc::invalid_argument, "/proc/self/status"))
		return 19;

	ca::dl::foreign_library moved{static_cast<ca::dl::foreign_library&&>(*user)};
	if (user->is_open() || !moved.is_open() || !user->cleanup())
		return 20;
	return moved.cleanup() && own == 8 ? 0 : 21;
}
