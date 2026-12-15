#ifndef ca_primitives_varargs_va_start_hpp
#define ca_primitives_varargs_va_start_hpp

#include "1-primitives/varargs/va_list.hpp"


// -- VA START ---------------------------------------------------------------

/* @DOC `ca_va_start(list, last)`: starts list, a ca::va_list, at the first argument after
   last, the variadic function's last named parameter. A macro: it reads the frame of the
   function it is written in. Each ca_va_start pairs with a ca_va_end. */
#define ca_va_start(list, last) __builtin_va_start((list), last)

#endif // ca_primitives_varargs_va_start_hpp
