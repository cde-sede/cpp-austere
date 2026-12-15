#include <errno.h>
#include <pthread.h>
#include <signal.h>
#include <stdarg.h>
#include <stdio.h>
#include <stdlib.h>
#include <string.h>

static thread_local int calls = 0;
static int started = 0;
static int finished = 0;

[[gnu::constructor]] static void start(void) {
	started = 1;
}

[[gnu::destructor]] static void finish(void) {
	finished = 1;
	const char* const path = getenv("CA_FOREIGN_FINISHED");
	if (path != nullptr) {
		FILE* const file = fopen(path, "w");
		if (file != nullptr) {
			fputs("finished", file);
			fclose(file);
		}
	}
}

extern "C" int foreign_started(void) {
	return started;
}

extern "C" int foreign_calls(void) {
	return ++calls;
}

extern "C" long foreign_sum(long a, long b, long c, long d, long e, long f, long g, long h) {
	return a + 2 * b + 3 * c + 4 * d + 5 * e + 6 * f + 7 * g + 8 * h;
}

extern "C" double foreign_mix(int a, double b, float c, long d) {
	return a + b * 2.0 + c * 4.0 + d;
}

extern "C" long foreign_total(int count, ...) {
	va_list arguments;
	va_start(arguments, count);
	long total = 0;
	for (int i = 0; i < count; ++i)
		total += va_arg(arguments, long);
	va_end(arguments);
	return total;
}

extern "C" int foreign_format(char* into, unsigned long size, int value, const char* text) {
	char* const copy = static_cast<char*>(malloc(64));
	if (copy == nullptr)
		return -1;
	const int written = snprintf(copy, 64, "%d:%s:%.2f", value, text, value / 4.0);
	strncpy(into, copy, size);
	free(copy);
	return written;
}

extern "C" int foreign_errno(void) {
	errno = 0;
	FILE* const file = fopen("/ca/no/such/file", "r");
	if (file != nullptr) {
		fclose(file);
		return 0;
	}
	return errno;
}

extern "C" const char* foreign_environment(const char* name) {
	return getenv(name);
}

static void* work(void* argument) {
	long* const value = static_cast<long*>(argument);
	*value = *value * 2 + foreign_calls();
	return argument;
}

extern "C" long foreign_thread(long value) {
	pthread_t thread;
	if (pthread_create(&thread, nullptr, &work, &value) != 0)
		return -1;
	void* result = nullptr;
	if (pthread_join(thread, &result) != 0 || result != &value)
		return -2;
	return value;
}

struct pair {
	long first;
	long second;
};

extern "C" pair foreign_pair(long value) {
	return pair{value, value * 3};
}

extern "C" int foreign_raise(int signal) {
	return raise(signal);
}
