#ifndef ca_primitives_coroutine_coroutine_handle_hpp
#define ca_primitives_coroutine_coroutine_handle_hpp

#include "1-primitives/coroutine/impl/std_coroutine.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- COROUTINE HANDLE ---------------------------------------------------

	/* @DOC std::coroutine_handle<P>: a suspended coroutine, to resume, test or destroy;
	   coroutine_handle<> for any coroutine. */
	template <typename P = void>
	using coroutine_handle = std::coroutine_handle<P>; // no-std: ignore

} // namespace ca

#endif // ca_primitives_coroutine_coroutine_handle_hpp
