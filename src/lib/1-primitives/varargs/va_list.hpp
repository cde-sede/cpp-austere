#ifndef ca_primitives_varargs_va_list_hpp
#define ca_primitives_varargs_va_list_hpp


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- VA LIST ------------------------------------------------------------

	/* @DOC The arguments after the named ones of a variadic function (C's `...`), read in
	   order: the target's va_list (on x86-64 an array of one register save descriptor, a
	   pointer once passed to a function). */
	using va_list = __builtin_va_list;

} // namespace ca

#endif // ca_primitives_varargs_va_list_hpp
