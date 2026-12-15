#ifndef ca_primitives_bit_impl_is_bit_signed_hpp
#define ca_primitives_bit_impl_is_bit_signed_hpp

#include "1-primitives/traits/impl/is_any_of.hpp"
#include "1-primitives/traits/is_integral.hpp"
#include "1-primitives/traits/is_signed.hpp"
#include "1-primitives/traits/remove_cv.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IS BIT SIGNED ------------------------------------------------------

	namespace impl {

		template <typename T>
		concept is_bit_signed = ca::is_integral<T> && ca::is_signed<T>
			&& !ca::impl::is_any_of<ca::remove_cv<T>, char, wchar_t>;

	} // namespace impl

} // namespace ca

#endif // ca_primitives_bit_impl_is_bit_signed_hpp
