#ifndef ca_primitives_varargs_va_arg_hpp
#define ca_primitives_varargs_va_arg_hpp

#include "1-primitives/varargs/impl/is_promoted.hpp"
#include "1-primitives/varargs/impl/va_list_handle.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- VA ARG -------------------------------------------------------------

	/* @DOC The next argument of list, as T; undefined when the caller passed another type or no
	   argument is left. T is a promoted type: a char or a float is read as int or double. list
	   is a ca::va_list variable or parameter. */
	template <typename T>
	requires ca::impl::is_promoted<T>
	[[nodiscard, gnu::always_inline]] inline auto va_arg(const ca::impl::va_list_handle list) noexcept -> T {
		return __builtin_va_arg(list, T);
	}

} // namespace ca

#endif // ca_primitives_varargs_va_arg_hpp
