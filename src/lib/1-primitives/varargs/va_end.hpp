#ifndef ca_primitives_varargs_va_end_hpp
#define ca_primitives_varargs_va_end_hpp

#include "1-primitives/varargs/va_list.hpp"


// -- VA END -----------------------------------------------------------------

/* @DOC `ca_va_end(list)`: ends list, started by ca_va_start or ca::va_copy, in the function
   that started it, before it returns. A macro: gcc never inlines a function that ends a
   list. */
#define ca_va_end(list) __builtin_va_end(list)

#endif // ca_primitives_varargs_va_end_hpp
