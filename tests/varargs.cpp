// expect: exit 0
// link: both
// ca::va_list and its operations: integers, pointers and doubles read in order, a list passed
// on to another function (the decayed parameter on x86-64) advancing the caller's, va_copy
// reading the rest twice.
#include "ca/integers.hpp"
#include "ca/varargs.hpp"

[[nodiscard]] static auto sum(const int count, ca::va_list list) noexcept -> long {

	long total = 0;
	for (int i = 0; i < count; ++i)
		total += ca::va_arg<int>(list);
	return total;
}

[[nodiscard]] static auto mixed(const int count, ...) noexcept -> long {

	ca::va_list list;
	ca_va_start(list, count);
	const long first = ca::va_arg<long>(list);
	const char* const text = ca::va_arg<const char*>(list);
	const double half = ca::va_arg<double>(list);
	ca::va_list again;
	ca::va_copy(again, list);
	const long rest = sum(count, list);
	const long twice = sum(count, again);
	ca_va_end(again);
	ca_va_end(list);
	if (text[0] != 'c' || half != 0.5)
		return -1;
	return first + rest + twice;
}

[[nodiscard]] static auto many(const int count, ...) noexcept -> double {

	ca::va_list list;
	ca_va_start(list, count);
	double total = 0.0;
	for (int i = 0; i < count; ++i)
		total += i % 2 == 0 ? ca::va_arg<double>(list) : static_cast<double>(ca::va_arg<ca::u64>(list));
	ca_va_end(list);
	return total;
}

auto main(void) -> int {

	if (mixed(3, 100L, "ca", 0.5F, 1, 2, 3) != 112L)
		return 1;
	if (many(10, 1.0, ca::u64{2U}, 3.0, ca::u64{4U}, 5.0, ca::u64{6U}, 7.0, ca::u64{8U}, 9.0, ca::u64{10U}) != 55.0)
		return 2;
	return 0;
}
