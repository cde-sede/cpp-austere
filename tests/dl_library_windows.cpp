// expect: exit 0
// dll: host dl/windows/host.cpp tests/dl/windows/host.def -Wl,--out-implib,{dir}/libhost.a
// dll: kernel dl/windows/kernel.cpp tests/dl/windows/kernel.def -Wl,--out-implib,{dir}/libkernel.a
// dll: base dl/windows/base.cpp tests/dl/windows/base.def -Wl,-e,DllMain -L{dir} -lhost -Wl,--out-implib,{dir}/libbase.a
// dll: user dl/windows/user.cpp -L{dir} -lbase -lhost -lkernel32
// dll: ghost dl/windows/base.cpp tests/dl/windows/ghost.def -L{dir} -lhost -Wl,--out-implib,{dir}/libghost.a
// dll: broken dl/windows/failing.cpp -DWANTS_SYMBOL -L{dir} -lhost
// dll: lacking dl/windows/failing.cpp -DWANTS_FUNCTION -L{dir} -lkernel
// dll: orphan dl/windows/failing.cpp -L{dir} -lghost
// dll: refusing dl/windows/failing.cpp -Wl,-e,DllMain -L{dir} -lbase
// dll: runtime dl/windows/runtime.cpp -fexceptions -L{dir} -lhost -lmsvcrt
// ca::dl::library on Windows: a DLL and the one it needs mapped by ca (relocations, imports by name
// and ordinal, forwarders, DllMain and thread callbacks, thread-local storage in threads older and
// newer than it, unwind tables), symbols from the host's offers and the program's exports, sharing,
// what fails and why.
#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/latch.hpp"
#include "3-system/thread/thread.hpp"
#include "5-collections/format/format.hpp"
#include "5-collections/trace/report.hpp"
#include "6-resources/dl/host_symbol.hpp"
#include "6-resources/dl/library.hpp"

extern "C" {

	__declspec(dllexport) int program_counter = 100;

	__declspec(dllexport) auto program_add(const int value) -> int {
		return value + 1;
	}

	__declspec(dllexport) auto program_shadowed(void) -> int {
		return 1;
	}

}

namespace {

	constexpr ca::usz NOTES = 256U;

	ca::atomic<int> counts[NOTES]{};

	auto note(const int value) -> void {
		counts[static_cast<ca::usz>(value) % NOTES].fetch_add(1);
	}

	auto noted(const int value) noexcept -> int {
		return counts[value].load();
	}

	auto host_shadowed(void) -> int {
		return 2;
	}

	const ca::dl::host_symbol HOST[] = {{"host_note", reinterpret_cast<void*>(&note)}, {"program_shadowed", reinterpret_cast<void*>(&host_shadowed)}};

	auto fails_with(const ca::sv::str name, const ca::error expected, const ca::sv::str text, const ca::sv::str more = "") noexcept -> bool {

		auto loaded = ca::dl::library::make(name, HOST);
		if (loaded)
			return false;
		ca::report<>& report = loaded.error();
		auto printed = ca::format("{}", report);
		const bool matches = report.error() == expected && printed && printed->view().contains(text) && printed->view().contains(more);
		if (printed)
			static_cast<void>(printed->cleanup());
		return report.cleanup() && matches;
	}

	// -- threads ------------------------------------------------------------

	struct early final {

		ca::latch loaded{1U};
		int (*bump)(void){nullptr};
		int (*intact)(void){nullptr};
		int seen{0};
	};

	auto use_block(void* const argument) noexcept -> void {

		early& e = *static_cast<early*>(argument);
		e.loaded.wait();
		if (e.bump != nullptr && e.intact() == 1 && e.bump() == 6 && e.bump() == 7)
			e.seen = 1;
	}

	auto threads(void) noexcept -> int {

		early older{};
		auto before = ca::sys::thread::make(&use_block, &older);
		if (!before)
			return 1;
		auto base = ca::dl::library::make(CA_TEST_LIBRARIES "/base.dll", HOST);
		const auto bump = base ? base->find_as<int(void)>("base_thread_bump") : ca::optional<int (*)(void)>{};
		const auto intact = base ? base->find_as<int(void)>("base_thread_intact") : ca::optional<int (*)(void)>{};
		if (bump && intact) {
			  older.bump = *bump;
			older.intact = *intact;
		}
		older.loaded.count_down();
		if (!before->join() || older.seen != 1)
			return 2;
		if ((*intact)() != 1 || (*bump)() != 6)
			return 3;
		const int started = noted(2);
		const int ended = noted(3);
		for (int i = 0; i < 4; ++i) {
			early newer{};
			  newer.bump = *bump;
			newer.intact = *intact;
			auto after = ca::sys::thread::make(&use_block, &newer);
			newer.loaded.count_down();
			if (!after || !after->join() || newer.seen != 1)
				return 4;
		}
		if ((*bump)() != 7 || noted(2) != started + 4 || noted(102) < 4 || noted(3) != ended + 4)
			return 5;
		if (!base->cleanup())
			return 6;
		early none{};
		auto last = ca::sys::thread::make(&use_block, &none);
		none.loaded.count_down();
		return last && last->join() && noted(2) == started + 4 ? 0 : 7;
	}

	// -- symbols ------------------------------------------------------------

	auto use(void) noexcept -> int {

		auto user = ca::dl::library::make(CA_TEST_LIBRARIES "/user.dll", HOST);
		if (!user)
			return 1;
		if (noted(1) != 1 || noted(101) != 1 || noted(0) != 0)
			return 2;
		if (user->soname() != "user.dll" || !user->path().ends_with("/user.dll") || user->image().sections().empty() || user->image().imports().size() != 3U)
			return 3;
		const auto sum = user->find_as<int(int)>("user_sum");
		if (!sum || (*sum)(5) != 5 + 42 + 7 + 100 || noted(15) != 1)
			return 4;
		const auto name = user->find_as<const char*(int)>("user_name");
		if (!name || ca::sv::str{(*name)(2)} != "two")
			return 5;
		const auto program = user->find_as<int(int)>("user_program");
		if (!program || (*program)(1) != 2 + 101 || program_counter != 101)
			return 6;
		const auto shadowed = user->find_as<int(void)>("user_shadowed");
		const auto process = user->find_as<int(void)>("user_process");
		if (!shadowed || (*shadowed)() != 2 || !process || (*process)() != 1)
			return 7;
		const auto value = user->find_as<int(void)>("base_value");
		if (!value || (*value)() != 42 || !user->find("base_process") || user->find("base_nowhere") || user->find("base_seventh") || user->find("GetCurrentProcessId"))
			return 8;

		auto base = ca::dl::library::make(CA_TEST_LIBRARIES "/base.dll");
		auto again = ca::dl::library::make("BASE.dll");
		if (!base || !again || noted(1) != 1 || again->path() != base->path() || base->find("user_sum"))
			return 9;
		if (!user->cleanup() || user->is_open() || noted(0) != 0 || !again->cleanup() || (*value)() != 42)
			return 10;
		return base->cleanup() && noted(0) == 1 && noted(100) == 1 ? 0 : 11;
	}

	auto failures(void) noexcept -> int {

		const int attached = noted(1);
		if (!fails_with(CA_TEST_LIBRARIES "/broken.dll", ca::errc::no_entry, "undefined symbol host_missing, needed by ", "ca_host.dll: not found"))
			return 1;
		if (!fails_with(CA_TEST_LIBRARIES "/lacking.dll", ca::errc::no_entry, "undefined symbol ca_no_such_function of ", "/lacking.dll"))
			return 2;
		if (!fails_with(CA_TEST_LIBRARIES "/orphan.dll", ca::errc::no_entry, "ca_ghost.dll: not found", "/orphan.dll"))
			return 3;
		if (!fails_with(CA_TEST_LIBRARIES "/nothing.dll", ca::errc::no_entry, "nothing.dll: cannot open"))
			return 4;
		if (!fails_with("ca_nothing.dll", ca::errc::no_entry, "ca_nothing.dll: not found"))
			return 5;
		if (!fails_with(CA_TEST_LIBRARIES "/libhost.a", ca::errc::not_supported, "not a PE32+ x86-64 DLL"))
			return 6;
		if (!fails_with("C:\\windows\\system32\\kernel32.dll", ca::errc::not_supported, "a library of the system"))
			return 7;
		if (noted(1) != attached || noted(0) != attached)
			return 8;
		if (!fails_with(CA_TEST_LIBRARIES "/refusing.dll", ca::errc::canceled, "/refusing.dll: its DllMain failed"))
			return 9;
		return noted(1) == attached + 1 && noted(0) == attached + 1 ? 0 : 10;
	}

	auto runtime(void) noexcept -> int {

		auto library = ca::dl::library::make(CA_TEST_LIBRARIES "/runtime.dll", HOST);
		if (!library || noted(50) != 1 || noted(51) != 0)
			return 1;
		const auto caught = library->find_as<int(int)>("runtime_caught");
		if (!caught || (*caught)(0) != 0 || (*caught)(21) != 42)
			return 2;
		const auto own = library->find_as<int(void)>("runtime_own");
		if (!own || (*own)() != 4 || (*own)() != 5)
			return 3;
		const auto length = library->find_as<int(const char*)>("runtime_length");
		if (!length || (*length)("seven!!") != 7)
			return 4;
		return library->cleanup() && noted(51) == 1 ? 0 : 5;
	}

} // namespace

auto main(void) -> int {

	int code = 0;
	if ((code = use()) != 0)
		return code;
	if ((code = threads()) != 0)
		return 20 + code;
	if ((code = failures()) != 0)
		return 30 + code;
	if ((code = runtime()) != 0)
		return 50 + code;
	return 0;
}
