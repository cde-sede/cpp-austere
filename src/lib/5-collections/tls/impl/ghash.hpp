#ifndef ca_collections_tls_impl_ghash_hpp
#define ca_collections_tls_impl_ghash_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- GHASH --------------------------------------------------------------

	/* @DOC A GHASH (NIST SP 800-38D 6.4) under way: the authenticator of GCM, a polynomial in a
	   secret of 16 bytes over the field of 2^128 elements. Its products are carry-less
	   multiplications of 64-bit halves, by the CPU's instruction or by integer multiplications of
	   words with three bits in four left empty: no table, and a time that depends on the number of
	   blocks alone. */
	class ghash final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::ghash;


			// -- private members --------------------------------------------

			ca::u64 _powers[8];
			ca::u64 _sum[2];
			bool _instructions;


		public:

			// -- methods ----------------------------------------------------

			/* @DOC Nothing hashed yet, under a secret of 16 bytes; instructions as for aes128. */
			auto begin(ca::span<const ca::byte> secret, bool instructions) noexcept -> void;

			/* @DOC bytes, then zeros up to a multiple of 16 bytes. */
			auto add(ca::span<const ca::byte> bytes) noexcept -> void;

			/* @DOC The 16 bytes of the hash; the secret is forgotten. */
			auto end(ca::span<ca::byte> hash) noexcept -> void;

	}; // class ghash

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_ghash_hpp
