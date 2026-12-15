#ifndef ca_primitives_varargs_va_copy_hpp
#define ca_primitives_varargs_va_copy_hpp

#include "1-primitives/varargs/impl/va_list_handle.hpp"
#include "1-primitives/varargs/va_list.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- VA COPY ------------------------------------------------------------

	/* @DOC Starts to at the argument from has reached, to read the rest twice. to is then ended
	   by its own ca_va_end, in the same function. */
	[[gnu::always_inline]] inline auto va_copy(ca::va_list& to, const ca::impl::va_list_handle from) noexcept -> void {
		__builtin_va_copy(to, from);
	}

} // namespace ca

#endif // ca_primitives_varargs_va_copy_hpp
