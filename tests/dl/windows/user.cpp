// Fixture of dl_library_windows: built as user.dll, without the C runtime; needs base.dll next to
// it, the system, and the host.

extern "C" {

	__declspec(dllimport) extern int base_counter;
	__declspec(dllimport) extern int program_counter;

	__declspec(dllimport) auto base_value(void) -> int;
	__declspec(dllimport) auto base_seventh(void) -> int;
	__declspec(dllimport) auto base_process(void) -> unsigned long;
	__declspec(dllimport) auto host_note(int value) -> void;
	__declspec(dllimport) auto program_add(int value) -> int;
	__declspec(dllimport) auto program_shadowed(void) -> int;
	__declspec(dllimport) auto GetCurrentProcessId(void) -> unsigned long;

	const char* user_names[] = {"zero", "one", "two"};

	__declspec(dllexport) auto user_name(const int index) -> const char* {
		return user_names[index];
	}

	__declspec(dllexport) auto user_sum(const int value) -> int {

		host_note(10 + value);
		return value + base_value() + base_seventh() + base_counter;
	}

	__declspec(dllexport) auto user_program(const int value) -> int {
		return program_add(value) + ++program_counter;
	}

	__declspec(dllexport) auto user_shadowed(void) -> int {
		return program_shadowed();
	}

	__declspec(dllexport) auto user_process(void) -> int {
		return base_process() == GetCurrentProcessId() && base_process() != 0U ? 1 : 0;
	}

}
