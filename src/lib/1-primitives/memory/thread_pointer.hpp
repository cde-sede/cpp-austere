#ifndef ca_primitives_memory_thread_pointer_hpp
#define ca_primitives_memory_thread_pointer_hpp


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- THREAD POINTER -----------------------------------------------------

	namespace impl {

		/* @DOC The thread pointer: the base the static thread-local block is found from (x86-64
		   %fs, read as the control block's pointer to itself at %fs:0; tpidr_el0 on AArch64).
		   The compiler takes it as fixed within a function, so code that switches it reads it
		   with its own asm. */
		[[nodiscard, gnu::always_inline]] inline auto thread_pointer(void) noexcept -> void* {
			return __builtin_thread_pointer();
		}

	} // namespace impl

} // namespace ca

#endif // ca_primitives_memory_thread_pointer_hpp
