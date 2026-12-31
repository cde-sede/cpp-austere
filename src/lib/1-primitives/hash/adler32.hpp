#ifndef ca_primitives_hash_adler32_hpp
#define ca_primitives_hash_adler32_hpp

#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- ADLER32 ------------------------------------------------------------

	/* @DOC Adler-32 of size bytes at data: the checksum of zlib streams, two sums modulo 65521.
	   previous is the checksum of what came before, 1 for nothing, so a message may be given
	   in pieces. Cheaper and weaker than crc32, weakest on short messages. */
	[[nodiscard]] inline auto adler32(const void* const data, ca::usz size, const ca::u32 previous = 1U) noexcept -> ca::u32 {

		constexpr ca::u32 modulus = 65521U;
		constexpr ca::usz run = 5552U;
		const ca::u8* at = static_cast<const ca::u8*>(data);
		ca::u32 low = previous & 0xFFFFU;
		ca::u32 high = previous >> 16U;
		while (size != 0U) {
			const ca::usz count = size < run ? size : run;
			for (ca::usz i = 0U; i < count; ++i) {
				 low += at[i];
				high += low;
			}
			 low %= modulus;
			high %= modulus;
			  at += count;
			size -= count;
		}
		return high << 16U | low;
	}

} // namespace ca

#endif // ca_primitives_hash_adler32_hpp
