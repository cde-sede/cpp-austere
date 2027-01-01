#ifndef ca_collections_tls_impl_disclosed_hpp
#define ca_collections_tls_impl_disclosed_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- DISCLOSED ----------------------------------------------------------

	/* @DOC Says that size bytes at data, made from secrets, are no secret themselves: whether a key
	   is well made, whether a tag is the one expected, a signature. It is said to the checker of
	   constant time (tests/tls_constant_time.cpp under Valgrind, where secrets are undefined bytes
	   and these become defined: memcheck's MAKE_MEM_DEFINED), so that it reports every branch on
	   a secret but those on what is said here. By itself the program does nothing: on x86-64,
	   five instructions that change no register; elsewhere, none. */
	inline auto disclose([[maybe_unused]] const void* const data, [[maybe_unused]] const ca::usz size) noexcept -> void {

#if ca_architecture(x86_64)
		constexpr ca::u64 MAKE_DEFINED = 0x4d430002U;
		volatile ca::u64 request[6] = {MAKE_DEFINED, reinterpret_cast<ca::u64>(data), size, 0U, 0U, 0U};
		ca::u64 answer = 0U;
		asm volatile(R"(
			rolq $3, %%rdi
			rolq $13, %%rdi
			rolq $61, %%rdi
			rolq $51, %%rdi
			xchgq %%rbx, %%rbx
		)" : "=d"(answer) : "a"(&request[0]), "0"(answer) : "cc", "memory");
#endif
	}

	/* @DOC value, disclosed. */
	template <typename T>
	[[nodiscard]] inline auto disclosed(T value) noexcept -> T {

		ca::tls::impl::disclose(&value, sizeof(T));
		return value;
	}

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_disclosed_hpp
