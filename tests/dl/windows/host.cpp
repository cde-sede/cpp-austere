// Fixture of dl_library_windows: what a plugin is linked against, whose import library names
// ca_host.dll, which is no file: its symbols come from the host's offers or the program's exports.

extern "C" {

	int program_counter = 0;

	auto host_note(int) -> void {
	}

	auto host_missing(void) -> void {
	}

	auto program_add(int) -> int {
		return 0;
	}

	auto program_shadowed(void) -> int {
		return 0;
	}

}
