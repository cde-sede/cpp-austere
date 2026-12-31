#ifndef ca_primitives_hash_crc32_hpp
#define ca_primitives_hash_crc32_hpp

#include "1-primitives/hash/impl/crc32_table.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- CRC32 --------------------------------------------------------------

	/* @DOC CRC-32 of size bytes at data: the checksum of gzip, zip, PNG and Ethernet (polynomial
	   0x04C11DB7, reflected). previous is the CRC of what came before, so a message may be
	   given in pieces: `crc32(b, m, crc32(a, n))` is the CRC of a then b. Eight bytes a step
	   from an 8 KiB table. Detects accidents, not tampering. */
	[[nodiscard]] inline auto crc32(const void* const data, ca::usz size, const ca::u32 previous = 0U) noexcept -> ca::u32 {

		const ca::u32 (&rows)[8][256] = ca::impl::crc32_rows._rows;
		const ca::u8* at = static_cast<const ca::u8*>(data);
		ca::u32 crc = ~previous;
		for (; size >= 8U; size -= 8U, at += 8) {
			const ca::u32 low = crc ^ (static_cast<ca::u32>(at[0]) | static_cast<ca::u32>(at[1]) << 8U | static_cast<ca::u32>(at[2]) << 16U
				| static_cast<ca::u32>(at[3]) << 24U);
			crc = rows[7][low & 0xFFU] ^ rows[6][(low >> 8U) & 0xFFU] ^ rows[5][(low >> 16U) & 0xFFU] ^ rows[4][low >> 24U]
				^ rows[3][at[4]] ^ rows[2][at[5]] ^ rows[1][at[6]] ^ rows[0][at[7]];
		}
		for (; size != 0U; --size, ++at)
			crc = (crc >> 8U) ^ rows[0][(crc ^ *at) & 0xFFU];
		return ~crc;
	}

} // namespace ca

#endif // ca_primitives_hash_crc32_hpp
