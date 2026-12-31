#ifndef ca_collections_digest_sha256_hpp
#define ca_collections_digest_sha256_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/array/array.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SHA256 -------------------------------------------------------------

	/* @DOC SHA-256 (FIPS 180-4): the 32-byte digest of any bytes, which no one can choose or
	   find two inputs for: Python's hashlib.sha256. `ca::sha256::of(data)` for bytes at hand;
	   an object for bytes that come in pieces, add as often as needed, then finish. 104 bytes,
	   copied as bytes, so that a copy gives the digest of what was added so far while the
	   original goes on. No memory, no failure; the time depends on the size of the data
	   alone. Not for passwords, which want a slow function, nor alone as a keyed check: see
	   ca::hmac_sha256. */
	class sha256 final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::sha256;


		public:

			// -- public types -----------------------------------------------

			/* @DOC A digest: 32 bytes. */
			using digest_type = ca::array<ca::byte, 32U>;


			// -- public constants -------------------------------------------

			/* @DOC Bytes of a digest. */
			static constexpr ca::usz SIZE = 32U;

			/* @DOC Bytes hashed at a time: the block HMAC is defined on. */
			static constexpr ca::usz BLOCK = 64U;


		private:

			// -- private members --------------------------------------------

			ca::u32 _words[8];
			ca::u64 _size;
			ca::byte _block[64];


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Nothing hashed yet. */
			sha256(void) noexcept;


			// -- public methods ---------------------------------------------

			/* @DOC data, after what was added before. */
			auto add(ca::span<const ca::byte> data) noexcept -> self&;

			/* @DOC The digest of everything added; the object is then as new. */
			[[nodiscard]] auto finish(void) noexcept -> digest_type;

			/* @DOC The digest of data. */
			[[nodiscard]] static auto of(ca::span<const ca::byte> data) noexcept -> digest_type;

	}; // class sha256

} // namespace ca

#endif // ca_collections_digest_sha256_hpp
