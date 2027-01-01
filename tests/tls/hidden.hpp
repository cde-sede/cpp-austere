// Secrets for a checker of constant time. Under Valgrind's memcheck, hide() makes bytes undefined:
// memcheck then follows them through every computation, and reports a branch or an address that
// depends on one, which is what code handling a secret must not have. reveal() makes them defined
// again: what is public by then (a signature, a share), before the test looks at it.
//
// These are memcheck's client requests (valgrind.h, memcheck.h: MAKE_MEM_UNDEFINED,
// MAKE_MEM_DEFINED, RUNNING_ON_VALGRIND), written here so that no header of Valgrind is needed:
// instructions that change nothing when the program runs by itself. x86-64 only; elsewhere they do
// nothing and is_checked() is false.
#ifndef ca_tests_tls_hidden_hpp
#define ca_tests_tls_hidden_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"

namespace tls_test {

	inline auto memcheck_request([[maybe_unused]] const ca::u64 request, [[maybe_unused]] const void* const data, [[maybe_unused]] const ca::usz size) noexcept -> ca::u64 {
		ca::u64 result = 0U;
#if ca_architecture(x86_64)
		volatile ca::u64 arguments[6] = {request, reinterpret_cast<ca::u64>(data), size, 0U, 0U, 0U};
		asm volatile(R"(
			rolq $3, %%rdi
			rolq $13, %%rdi
			rolq $61, %%rdi
			rolq $51, %%rdi
			xchgq %%rbx, %%rbx
		)" : "=d"(result) : "a"(&arguments[0]), "0"(result) : "cc", "memory");
#endif
		return result;
	}

	/* Whether the program runs under Valgrind. */
	[[nodiscard]] inline auto is_checked(void) noexcept -> bool {
		return memcheck_request(0x1001U, nullptr, 0U) != 0U;
	}

	inline auto hide(const void* const data, const ca::usz size) noexcept -> void {
		(void)memcheck_request(0x4d430001U, data, size);
	}

	inline auto reveal(const void* const data, const ca::usz size) noexcept -> void {
		(void)memcheck_request(0x4d430002U, data, size);
	}

	template <typename T>
	inline auto hide(T& value) noexcept -> void {
		tls_test::hide(&value, sizeof(T));
	}

	template <typename T>
	inline auto reveal(T& value) noexcept -> void {
		tls_test::reveal(&value, sizeof(T));
	}

} // namespace tls_test

#endif // ca_tests_tls_hidden_hpp
