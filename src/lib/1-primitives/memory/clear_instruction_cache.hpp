#ifndef ca_primitives_memory_clear_instruction_cache_hpp
#define ca_primitives_memory_clear_instruction_cache_hpp


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- CLEAR INSTRUCTION CACHE --------------------------------------------

	/* @DOC Makes the instructions written to [begin, end) the ones fetched, before code generated
	   or patched there runs. Nothing on x86-64, whose instruction fetch follows stores; on
	   other targets a cache maintenance sequence, or a call to __clear_cache (libgcc,
	   compiler-rt). */
	inline auto clear_instruction_cache(void* const begin, void* const end) noexcept -> void {
		__builtin___clear_cache(static_cast<char*>(begin), static_cast<char*>(end));
	}

} // namespace ca

#endif // ca_primitives_memory_clear_instruction_cache_hpp
