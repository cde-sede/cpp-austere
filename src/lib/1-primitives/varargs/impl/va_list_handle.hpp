#ifndef ca_primitives_varargs_impl_va_list_handle_hpp
#define ca_primitives_varargs_impl_va_list_handle_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/varargs/va_list.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- VA LIST HANDLE -----------------------------------------------------

	namespace impl {

#if ca_architecture(x86_64) && !ca_platform(windows)

		/* @DOC How the functions of varargs/ take a list: one type for a ca::va_list variable
		   and for a ca::va_list parameter, which are not the same type where va_list is an
		   array. On x86-64 the pointer the array decays to, which a parameter already is; not
		   on Windows, whose va_list is a plain pointer. */
		using va_list_handle = decltype(+*static_cast<ca::va_list*>(nullptr));

#else

		using va_list_handle = ca::va_list&;

#endif

	} // namespace impl

} // namespace ca

#endif // ca_primitives_varargs_impl_va_list_handle_hpp
