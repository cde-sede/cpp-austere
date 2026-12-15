#ifndef ca_primitives_varargs_impl_is_promoted_hpp
#define ca_primitives_varargs_impl_is_promoted_hpp

#include "1-primitives/traits/impl/is_any_of.hpp"
#include "1-primitives/traits/remove_cv.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IS PROMOTED --------------------------------------------------------

	namespace impl {

		/* @DOC A type a variadic call can pass as it is: bool, the character types, short and
		   float arrive promoted to int, unsigned or double. */
		template <typename T>
		concept is_promoted = !ca::impl::is_any_of<ca::remove_cv<T>, bool, char, signed char, unsigned char, char8_t,
			char16_t, char32_t, wchar_t, short, unsigned short, float>;

	} // namespace impl

} // namespace ca

#endif // ca_primitives_varargs_impl_is_promoted_hpp
