#ifndef ca_primitives_memory_thread_pointer_hpp
#define ca_primitives_memory_thread_pointer_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- THREAD POINTER -----------------------------------------------------

	namespace impl {

		/* @DOC The thread pointer: the base the static thread-local block is found from (x86-64
		   %fs, read as the control block's pointer to itself at %fs:0; tpidr_el0 on AArch64).
		   The compiler takes it as fixed within a function, so code that switches it reads it
		   with its own asm. On Windows x86-64 the thread environment block, %gs:0x30, as the
		   compilers have no builtin there. On macOS the pthread_t, first slot of the thread's
		   data: %gs:0 on x86-64, at tpidrro_el0 (whose low bits may hold a CPU number) on
		   AArch64. */
		[[nodiscard, gnu::always_inline]] inline auto thread_pointer(void) noexcept -> void* {

#if ca_platform(windows) && ca_architecture(x86_64)
			void* block = nullptr;
			asm("movq %%gs:0x30, %0" : "=r"(block));
			return block;
#elif ca_platform(macos) && ca_architecture(x86_64)
			void* self = nullptr;
			asm("movq %%gs:0, %0" : "=r"(self));
			return self;
#elif ca_platform(macos) && ca_architecture(aarch64)
			decltype(sizeof(0)) data = 0U;
			asm("mrs %0, tpidrro_el0" : "=r"(data));
			return *reinterpret_cast<void**>(data & ~decltype(sizeof(0)){7U});
#else
			return __builtin_thread_pointer();
#endif
		}

	} // namespace impl

} // namespace ca

#endif // ca_primitives_memory_thread_pointer_hpp
