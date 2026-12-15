#ifndef ca_primitives_atomic_impl_is_atomic_value_hpp
#define ca_primitives_atomic_impl_is_atomic_value_hpp

#include "1-primitives/traits/has_unique_object_representations.hpp"
#include "1-primitives/traits/is_const.hpp"
#include "1-primitives/traits/is_integral.hpp"
#include "1-primitives/traits/is_pointer.hpp"
#include "1-primitives/traits/is_scalar.hpp"
#include "1-primitives/traits/is_trivially_copyable.hpp"
#include "1-primitives/traits/is_volatile.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IS ATOMIC VALUE ----------------------------------------------------

	namespace impl {

		/* @DOC A type ca::atomic and ca::atomic_ref hold: copied as bytes, and either a scalar
		   (integer, pointer, enum, float) or bytes without padding, since a compare-exchange
		   compares every byte, padding included. Lock-free size is checked by each class. */
		template <typename T>
		concept is_atomic_value = ca::is_trivially_copyable<T> && !ca::is_const<T> && !ca::is_volatile<T>
			&& (ca::is_scalar<T> || ca::has_unique_object_representations<T>);

		/* @DOC Integers and pointers, which the _n builtins take by value. */
		template <typename T>
		concept is_atomic_word = ca::is_integral<T> || ca::is_pointer<T>;

	} // namespace impl

} // namespace ca

#endif // ca_primitives_atomic_impl_is_atomic_value_hpp
