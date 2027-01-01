#ifndef ca_collections_tls_impl_aes128_hpp
#define ca_collections_tls_impl_aes128_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u16.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- AES128 -------------------------------------------------------------

	/* @DOC AES-128 (FIPS 197) with a key set, encrypting only: what GCM needs. Two ways, the same
	   results: the CPU's AES instructions, or, bit-sliced, 64-bit words of logic that hold one bit
	   of each byte of four blocks, the S-box computed as an inverse in the field of 256 elements.
	   Neither looks anything up in a table: the time depends on the number of blocks alone. */
	class aes128 final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::aes128;


			// -- private members --------------------------------------------

			ca::byte _keys[176];
			ca::u16 _sliced[88];
			bool _instructions;


		public:

			// -- methods ----------------------------------------------------

			/* @DOC Sets a key of 16 bytes; instructions says which way, and may be true only when
			   has_aes_instructions(). */
			auto begin(ca::span<const ca::byte> key, bool instructions) noexcept -> void;

			/* @DOC Encrypts the blocks of 16 bytes of in, a whole number of them, into out, of the
			   same size, which may be the same memory. */
			auto encrypt(ca::span<const ca::byte> in, ca::span<ca::byte> out) const noexcept -> void;

	}; // class aes128

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_aes128_hpp
