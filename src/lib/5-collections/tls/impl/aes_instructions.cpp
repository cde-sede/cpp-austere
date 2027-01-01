#include "1-primitives/config/architecture.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/impl/cpu_features.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/aes_instructions.hpp"


#if ca_architecture(x86_64) && ca_target_feature(sse2)

namespace {

	constexpr ca::usz BLOCK = 16U;

	/* Four blocks at once, the rounds of each overlapping the others'. */
	auto encrypt_four(const ca::byte* keys, const ca::byte* const in, ca::byte* const out) noexcept -> void {

		ca::usz rounds = 9U;
		asm volatile(R"(
			movdqu (%[keys]), %%xmm4
			movdqu (%[in]), %%xmm0
			movdqu 16(%[in]), %%xmm1
			movdqu 32(%[in]), %%xmm2
			movdqu 48(%[in]), %%xmm3
			pxor %%xmm4, %%xmm0
			pxor %%xmm4, %%xmm1
			pxor %%xmm4, %%xmm2
			pxor %%xmm4, %%xmm3
		1:
			add $16, %[keys]
			movdqu (%[keys]), %%xmm4
			aesenc %%xmm4, %%xmm0
			aesenc %%xmm4, %%xmm1
			aesenc %%xmm4, %%xmm2
			aesenc %%xmm4, %%xmm3
			dec %[rounds]
			jnz 1b
			movdqu 16(%[keys]), %%xmm4
			aesenclast %%xmm4, %%xmm0
			aesenclast %%xmm4, %%xmm1
			aesenclast %%xmm4, %%xmm2
			aesenclast %%xmm4, %%xmm3
			movdqu %%xmm0, (%[out])
			movdqu %%xmm1, 16(%[out])
			movdqu %%xmm2, 32(%[out])
			movdqu %%xmm3, 48(%[out])
			pxor %%xmm0, %%xmm0
			pxor %%xmm1, %%xmm1
			pxor %%xmm2, %%xmm2
			pxor %%xmm3, %%xmm3
			pxor %%xmm4, %%xmm4
		)" : [keys] "+r"(keys), [rounds] "+r"(rounds) : [in] "r"(in), [out] "r"(out) : "xmm0", "xmm1", "xmm2", "xmm3", "xmm4", "cc", "memory");
	}

} // namespace


[[nodiscard]] auto ca::tls::impl::has_aes_instructions(void) noexcept -> bool {
	return ca::impl::read_cpu_features()._aes;
}

auto ca::tls::impl::aes128_encrypt_instructions(const ca::byte* const keys, const ca::byte* in, ca::byte* out, ca::usz count) noexcept -> void {

	for (; count >= 4U; count -= 4U, in += 4U * BLOCK, out += 4U * BLOCK)
		encrypt_four(keys, in, out);
	if (count == 0U)
		return;
	ca::byte last[4U * BLOCK] = {};
	ca::copy_bytes(last, in, count * BLOCK);
	encrypt_four(keys, last, last);
	ca::copy_bytes(out, last, count * BLOCK);
	ca::wipe_bytes(last, sizeof(last));
}

#else

[[nodiscard]] auto ca::tls::impl::has_aes_instructions(void) noexcept -> bool {
	return false;
}

auto ca::tls::impl::aes128_encrypt_instructions(const ca::byte*, const ca::byte*, ca::byte*, ca::usz) noexcept -> void {
}

#endif
