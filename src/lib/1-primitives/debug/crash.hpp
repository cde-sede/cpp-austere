#ifndef ca_primitives_debug_crash_hpp
#define ca_primitives_debug_crash_hpp


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- CRASH --------------------------------------------------------------

	/* @DOC Stops the program with an illegal instruction, right here, whatever contexts are
	   around: for states nothing may run past, which ca::trap would hand to a context (a smashed
	   stack, a broken runtime invariant). Touches no memory, thread-local storage included. */
	[[noreturn, gnu::always_inline]] inline auto crash(void) noexcept -> void {
		__builtin_trap();
	}

} // namespace ca

#endif // ca_primitives_debug_crash_hpp
