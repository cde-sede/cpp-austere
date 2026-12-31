#ifndef ca_collections_compress_impl_deflate_codes_hpp
#define ca_collections_compress_impl_deflate_codes_hpp

#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u8.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- DEFLATE CODES ------------------------------------------------------

	namespace impl {

		/* @DOC The tables of RFC 1951, shared by inflate_into and deflate_into. Length symbol 257 +
		   i stands for the match lengths from LENGTH_BASE[i], LENGTH_EXTRA[i] more bits telling
		   which; distance symbol i likewise; CODE_LENGTH_ORDER is the order a block header lists
		   the lengths of the code of the code lengths in. */
		inline constexpr ca::u16 LENGTH_BASE[29] = {3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 15, 17, 19, 23, 27, 31, 35, 43, 51, 59, 67, 83, 99, 115, 131, 163, 195, 227, 258};

		inline constexpr ca::u8 LENGTH_EXTRA[29] = {0, 0, 0, 0, 0, 0, 0, 0, 1, 1, 1, 1, 2, 2, 2, 2, 3, 3, 3, 3, 4, 4, 4, 4, 5, 5, 5, 5, 0};

		inline constexpr ca::u16 DISTANCE_BASE[30] = {1, 2, 3, 4, 5, 7, 9, 13, 17, 25, 33, 49, 65, 97, 129, 193, 257, 385, 513, 769, 1025, 1537, 2049, 3073, 4097, 6145, 8193, 12289, 16385, 24577};

		inline constexpr ca::u8 DISTANCE_EXTRA[30] = {0, 0, 0, 0, 1, 1, 2, 2, 3, 3, 4, 4, 5, 5, 6, 6, 7, 7, 8, 8, 9, 9, 10, 10, 11, 11, 12, 12, 13, 13};

		inline constexpr ca::u8 CODE_LENGTH_ORDER[19] = {16, 17, 18, 0, 8, 7, 9, 6, 10, 5, 11, 4, 12, 3, 13, 2, 14, 1, 15};

		/* @DOC The length in bits of literal and length symbol `symbol` in a block of fixed codes. */
		[[nodiscard]] constexpr auto fixed_length(const ca::u16 symbol) noexcept -> ca::u8 {
			return symbol < 144U ? 8U : symbol < 256U ? 9U : symbol < 280U ? 7U : 8U;
		}

	} // namespace impl

} // namespace ca

#endif // ca_collections_compress_impl_deflate_codes_hpp
