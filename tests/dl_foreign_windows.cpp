// expect: exit 0
// dll: host dl/windows/host.cpp tests/dl/windows/host.def -Wl,--out-implib,{dir}/libhost.a
// ca::dl::foreign_library on Windows: LoadLibrary, plain calls, sections with nothing to block.
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/format/format.hpp"
#include "5-collections/trace/report.hpp"
#include "6-resources/dl/foreign_call.hpp"
#include "6-resources/dl/foreign_callable.hpp"
#include "6-resources/dl/foreign_library.hpp"
#include "6-resources/dl/foreign_section.hpp"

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

	auto math = ca::dl::foreign_library::make("msvcrt.dll", ca::dl::foreign_binding::global);
	if (!math || !math->is_open() || math->native() == nullptr || !ca::dl::foreign_callable())
		return 1;
	const auto power = math->find_as<double(double, double)>("pow");
	if (!power || ca::dl::foreign_call(*power, 2.0, 10.0) != 1024.0 || math->find("ca_no_such_symbol"))
		return 2;
	const auto format = math->find_as<int(char*, const char*, ...)>("sprintf");
	char text[32] = {};
	auto section = ca::dl::foreign_section::make();
	if (!format || ca::dl::foreign_call(*format, text, "%d:%s", 6, "six") != 5 || ca::sv::str{text} != "6:six" || !section.cleanup())
		return 3;
	ca::dl::foreign_library moved{static_cast<ca::dl::foreign_library&&>(*math)};
	if (math->is_open() || !math->cleanup() || !moved.cleanup() || moved.find("pow"))
		return 4;
	auto path = ca::dl::foreign_library::make(CA_TEST_LIBRARIES "/host.dll");
	if (!path || !path->find("program_add") || !path->cleanup())
		return 5;
	if (!fails_with("ca_nothing.dll", ca::errc::no_entry, "ca_nothing.dll: not found"))
		return 6;
	return fails_with(CA_TEST_LIBRARIES "/libhost.a", ca::errc::invalid_argument, "libhost.a: not a library") ? 0 : 7;
}
