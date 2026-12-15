#ifndef ca_primitives_coroutine_coroutine_traits_hpp
#define ca_primitives_coroutine_coroutine_traits_hpp

#include "1-primitives/coroutine/impl/std_coroutine.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- COROUTINE TRAITS ---------------------------------------------------

	/* @DOC std::coroutine_traits<R, Args...>: promise_type, the promise of a coroutine returning
	   R, R::promise_type unless specialized. */
	template <typename R, typename... Args>
	using coroutine_traits = std::coroutine_traits<R, Args...>; // no-std: ignore

} // namespace ca

#endif // ca_primitives_coroutine_coroutine_traits_hpp
