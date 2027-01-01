#ifndef ca_primitives_integers_u128_hpp
#define ca_primitives_integers_u128_hpp


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- U128 ---------------------------------------------------------------

	/* @DOC Unsigned, exactly 128 bits: the compiler's own, on the 64-bit targets that have it. For
	   the products of 64-bit limbs; not among the types ca::uint_of chooses from. */
	__extension__ typedef unsigned __int128 u128;

} // namespace ca

#endif // ca_primitives_integers_u128_hpp
