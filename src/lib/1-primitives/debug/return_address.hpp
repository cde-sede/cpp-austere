#ifndef ca_primitives_debug_return_address_hpp
#define ca_primitives_debug_return_address_hpp


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- RETURN ADDRESS -----------------------------------------------------

	namespace impl {

		/* @DOC Where the function this is inlined into returns to, as its caller's code
		   addresses it: what a target adds to a stored return address (pointer
		   authentication, segment bits) is removed. */
		[[nodiscard, gnu::always_inline]] inline auto return_address(void) noexcept -> const void* {
			return __builtin_extract_return_addr(__builtin_return_address(0));
		}

	} // namespace impl

} // namespace ca

#endif // ca_primitives_debug_return_address_hpp
