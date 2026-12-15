#ifndef ca_primitives_floats_impl_is_float_format_hpp
#define ca_primitives_floats_impl_is_float_format_hpp

#include "1-primitives/config/architecture.hpp"
#include "1-primitives/floats/f128.hpp"
#include "1-primitives/floats/f16.hpp"
#include "1-primitives/traits/is_floating_point.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/remove_cv.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IS FLOAT FORMAT ----------------------------------------------------

	namespace impl {

		/* @DOC ca::f16 and ca::f128 where they exist: the floating-point types ca::limits
		   describes beyond the three of ca::is_floating_point, which they stay out of, so code
		   generic over arithmetic types never meets one. */
		template <typename T>
		concept is_extended_float = false
#if ca_target_feature(f16)
			|| ca::is_same<ca::remove_cv<T>, ca::f16>
#endif
#if ca_target_feature(f128)
			|| ca::is_same<ca::remove_cv<T>, ca::f128>
#endif
			;

		/* @DOC A floating-point type ca::limits describes. */
		template <typename T>
		concept is_float_format = ca::is_floating_point<T> || ca::impl::is_extended_float<T>;

	} // namespace impl

} // namespace ca

#endif // ca_primitives_floats_impl_is_float_format_hpp
