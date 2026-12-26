// Fixture of dl_library_windows: built as runtime.dll with the C and C++ runtimes linked in: their
// start, a constructor and a destructor, exceptions thrown and caught, a thread-local variable.
#include <stdlib.h>
#include <string.h>

extern "C" __declspec(dllimport) auto host_note(int value) -> void;

struct announced {

	announced(void) {
		host_note(50);
	}

	~announced(void) {
		host_note(51);
	}
};

static announced alive;

static thread_local int own = 3;

[[gnu::noinline]] static auto thrower(const int value) -> int {

	if (value > 0)
		throw value;
	return 0;
}

extern "C" __declspec(dllexport) auto runtime_caught(const int value) -> int {

	try {
		return thrower(value);
	}
	catch (const int thrown) {
		return thrown * 2;
	}
}

extern "C" __declspec(dllexport) auto runtime_own(void) -> int {
	return ++own;
}

extern "C" __declspec(dllexport) auto runtime_length(const char* const text) -> int {

	char* const copy = static_cast<char*>(malloc(strlen(text) + 1U));
	strcpy(copy, text);
	const int size = static_cast<int>(strlen(copy));
	free(copy);
	return size;
}
