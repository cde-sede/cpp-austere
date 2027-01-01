#ifndef ca_collections_tls_impl_sha256_hpp
#define ca_collections_tls_impl_sha256_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- SHA256 -------------------------------------------------------------

	/* @DOC A SHA-256 (FIPS 180-4) under way: 104 bytes, copied as bytes. Its time depends on the
	   size of what is hashed only. */
	class sha256 final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::sha256;


			// -- private members --------------------------------------------

			ca::u32 _words[8];
			ca::u64 _size;
			ca::byte _block[64];


		public:

			// -- methods ----------------------------------------------------

			/* @DOC Nothing hashed yet. */
			auto begin(void) noexcept -> void;

			/* @DOC bytes, after those given before. */
			auto add(ca::span<const ca::byte> bytes) noexcept -> void;

			/* @DOC The digest of everything added, into 32 bytes; begin comes next. */
			auto end(ca::span<ca::byte> digest) noexcept -> void;

	}; // class sha256

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_sha256_hpp
