#ifndef ca_collections_tls_impl_poly1305_hpp
#define ca_collections_tls_impl_poly1305_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- POLY1305 -----------------------------------------------------------

	/* @DOC A Poly1305 (RFC 8439 2.5) under way: the authenticator of one message under a key used
	   once. Multiplications of 64-bit limbs and no branch on what it holds: its time depends on the
	   size of the message alone. */
	class poly1305 final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tls::impl::poly1305;


			// -- private members --------------------------------------------

			ca::u64 _r[2];
			ca::u64 _h[3];
			ca::u64 _pad[2];
			ca::byte _block[16];
			ca::usz _held;


		public:

			// -- methods ----------------------------------------------------

			/* @DOC Nothing authenticated yet, under a 32-byte key. */
			auto begin(ca::span<const ca::byte> key) noexcept -> void;

			/* @DOC bytes, after those given before. */
			auto add(ca::span<const ca::byte> bytes) noexcept -> void;

			/* @DOC Zeros up to the next multiple of 16 bytes, none when at one (RFC 8439 2.8). */
			auto pad(void) noexcept -> void;

			/* @DOC The 16-byte tag of everything added; the key is forgotten. */
			auto end(ca::span<ca::byte> tag) noexcept -> void;


		private:

			// -- private methods --------------------------------------------

			auto _take(const ca::byte* data, ca::usz count, ca::u64 high) noexcept -> void;

	}; // class poly1305

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_poly1305_hpp
