// Fixture of dl_library_windows: libraries that must not load, each with one of these: a symbol
// nobody has, a library nobody has, a function kernel32.dll has not, a DllMain that refuses.

extern "C" {

#if defined(WANTS_SYMBOL)
	__declspec(dllimport) auto host_missing(void) -> void;
#	define USE host_missing()
#elif defined(WANTS_FUNCTION)
	__declspec(dllimport) auto ca_no_such_function(void) -> void;
#	define USE ca_no_such_function()
#else
	__declspec(dllimport) auto base_value(void) -> int;
#	define USE static_cast<void>(base_value())
#endif

	__declspec(dllexport) auto failing(void) -> void {
		USE;
	}

	auto DllMain(void*, unsigned long, void*) -> int {
		return 0;
	}

}
