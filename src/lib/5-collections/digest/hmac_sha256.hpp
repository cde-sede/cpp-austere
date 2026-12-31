#ifndef ca_collections_digest_hmac_sha256_hpp
#define ca_collections_digest_hmac_sha256_hpp

#include "1-primitives/integers/byte.hpp"
#include "2-vocabulary/span.hpp"
#include "5-collections/digest/sha256.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HMAC SHA256 --------------------------------------------------------

	/* @DOC HMAC (RFC 2104) with SHA-256: a 32-byte tag of a message that only the holders of
	   the key can make or check: Python's hmac with hashlib.sha256. It tells that a message
	   comes from someone who has the key and was not changed since: signed cookies, webhook
	   signatures, API requests. `ca::hmac_sha256::of(key, message)` makes a tag and
	   `verify(key, message, tag)` checks one; an object, made with the key, takes a message
	   in pieces. The key is any bytes, 32 random ones at best; longer than 64 it is hashed
	   first. No memory, no failure. Always check with verify, never by comparing tags with
	   ==: verify takes the same time wherever the tags differ, so that the time tells nothing
	   of the right one. */
	class hmac_sha256 final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::hmac_sha256;


		public:

			// -- public types -----------------------------------------------

			/* @DOC A tag: 32 bytes. */
			using digest_type = ca::sha256::digest_type;


		private:

			// -- private members --------------------------------------------

			ca::sha256 _keyed;
			ca::sha256 _inner;
			ca::sha256 _outer;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Ready for a message under key. */
			explicit hmac_sha256(ca::span<const ca::byte> key) noexcept;


			// -- public methods ---------------------------------------------

			/* @DOC data, after what was added before. */
			auto add(ca::span<const ca::byte> data) noexcept -> self&;

			/* @DOC The tag of everything added; the object is then as made, with the same key. */
			[[nodiscard]] auto finish(void) noexcept -> digest_type;

			/* @DOC The tag of message under key. */
			[[nodiscard]] static auto of(ca::span<const ca::byte> key, ca::span<const ca::byte> message) noexcept -> digest_type;

			/* @DOC True when tag is the tag of message under key, all 32 bytes of it, in a time
			   that does not depend on where it differs. */
			[[nodiscard]] static auto verify(ca::span<const ca::byte> key, ca::span<const ca::byte> message, ca::span<const ca::byte> tag) noexcept -> bool;

	}; // class hmac_sha256

} // namespace ca

#endif // ca_collections_digest_hmac_sha256_hpp
