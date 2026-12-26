// Fixture of dl_library_windows: built as base.dll, without the C runtime. Pointers in data, a
// function by ordinal alone, forwarders, thread-local storage as compilers lay it out, a DllMain
// that tells the host.

extern "C" {

	auto host_note(int value) -> void;

	extern unsigned long _tls_index;
	unsigned long _tls_index = 99U;

	[[gnu::section(".tls")]] int tls_start = 5;
	[[gnu::section(".tls$A")]] int* tls_pointer = &tls_start;
	[[gnu::section(".tls$Z")]] int tls_end = 0;

	static auto notice(void*, const unsigned long reason, void*) -> void {
		host_note(100 + static_cast<int>(reason));
	}

	using callback = void (*)(void*, unsigned long, void*);

	callback callbacks[] = {notice, nullptr};

	/* The linker makes a directory of it by its name. */
	extern const struct tls_directory {

		const void* begin;
		const void* end;
		unsigned long* index;
		const callback* functions;
		unsigned int zeros;
		unsigned int flags;

	} _tls_used;

	const tls_directory _tls_used = {&tls_start, &tls_end, &_tls_index, callbacks, 64U, 0U};

}

static auto block(void) -> char* {

	char** blocks = nullptr;
	asm("movq %%gs:0x58, %0" : "=r"(blocks));
	return blocks[_tls_index];
}

static auto twice(const int value) -> int {
	return 2 * value;
}

static auto thrice(const int value) -> int {
	return 3 * value;
}

extern "C" {

	int base_counter = 0;

	int (*base_table[2])(int) = {twice, thrice};

	auto base_value(void) -> int {
		return 40 + base_table[0](1) + base_table[1](0);
	}

	auto base_seventh(void) -> int {
		return 7;
	}

	auto base_thread_bump(void) -> int {
		return ++*reinterpret_cast<int*>(block());
	}

	/* The pointer among the first bytes was relocated, and the zeros after them are there. */
	auto base_thread_intact(void) -> int {

		const char* const own = block();
		const long long size = reinterpret_cast<const char*>(&tls_end) - reinterpret_cast<const char*>(&tls_start);
		int* const pointer = *reinterpret_cast<int* const*>(own + (reinterpret_cast<const char*>(&tls_pointer) - reinterpret_cast<const char*>(&tls_start)));
		for (long long i = 0; i < 64; ++i) {
			if (own[size + i] != 0)
				return 0;
		}
		return pointer == &tls_start && *pointer == 5 ? 1 : 0;
	}

	auto DllMain(void*, const unsigned long reason, void*) -> int {

		if (reason == 1U)
			base_counter += 100;
		host_note(static_cast<int>(reason));
		return 1;
	}

}
