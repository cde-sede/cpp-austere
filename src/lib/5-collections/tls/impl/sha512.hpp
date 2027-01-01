#ifndef ca_collections_tls_impl_sha512_hpp
#define ca_collections_tls_impl_sha512_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- SHA512 -------------------------------------------------------------

	/* @DOC A SHA-512 or a SHA-384 (FIPS 180-4) under way: Ed25519 hashes with the first, signatures
	   on P-384 with the second. Messages under 2^61 bytes. Its time depends on the size of what is
	   hashed only. */
	class sha512 final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::sha512;


			// -- private members --------------------------------------------

			ca::u64 _words[8];
			ca::u64 _size;
			ca::byte _block[128];


		public:

			// -- methods ----------------------------------------------------

			/* @DOC Nothing hashed yet: SHA-512, or SHA-384. */
			auto begin(void) noexcept -> void;

			auto begin_384(void) noexcept -> void;

			/* @DOC bytes, after those given before. */
			auto add(ca::span<const ca::byte> bytes) noexcept -> void;

			/* @DOC The digest of everything added, as many bytes of it as digest has room for: 64 of
			   SHA-512, 48 of SHA-384. */
			auto end(ca::span<ca::byte> digest) noexcept -> void;

	}; // class sha512

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_sha512_hpp
