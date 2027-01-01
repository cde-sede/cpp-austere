#ifndef ca_collections_tls_impl_aes_instructions_hpp
#define ca_collections_tls_impl_aes_instructions_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- AES INSTRUCTIONS ---------------------------------------------------

	/* @DOC Whether this CPU has instructions for AES rounds and carry-less multiplication, and ca
	   uses them: AES-NI with PCLMULQDQ on x86-64. The two functions below may be called then only. */
	[[nodiscard]] auto has_aes_instructions(void) noexcept -> bool;

	/* @DOC AES-128 on count blocks of 16 bytes, from in to out (which may be in), with the 11 round
	   keys at keys, 176 bytes. */
	auto aes128_encrypt_instructions(const ca::byte* keys, const ca::byte* in, ca::byte* out, ca::usz count) noexcept -> void;

	/* @DOC The product of a and b as polynomials over two elements, 127 bits in low and high. */
	[[gnu::always_inline]] inline auto carryless_multiply_instruction([[maybe_unused]] const ca::u64 a, [[maybe_unused]] const ca::u64 b, ca::u64& low, ca::u64& high) noexcept -> void {

#if ca_architecture(x86_64) && ca_target_feature(sse2)
		asm volatile(R"(
			movq %[a], %%xmm0
			movq %[b], %%xmm1
			pclmulqdq $0, %%xmm1, %%xmm0
			movq %%xmm0, %[low]
			psrldq $8, %%xmm0
			movq %%xmm0, %[high]
		)" : [low] "=&r"(low), [high] "=&r"(high) : [a] "r"(a), [b] "r"(b) : "xmm0", "xmm1");
#else
		 low = 0U;
		high = 0U;
#endif
	}

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_aes_instructions_hpp
