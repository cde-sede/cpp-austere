#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/u8.hpp"
#include "5-collections/http/impl/huffman.hpp"


namespace {

	constexpr ca::usz SYMBOLS = 257U;
	constexpr ca::u32 SHORTEST = 5U;
	constexpr ca::u32 LONGEST = 30U;

	/* The bits of each symbol's code, the end symbol last. The code is canonical, so this is all of
	   it: codes go up with their length, then with the symbol. */
	constexpr ca::u8 LENGTHS[SYMBOLS] = {
		13, 23, 28, 28, 28, 28, 28, 28, 28, 24, 30, 28, 28, 30, 28, 28,
		28, 28, 28, 28, 28, 28, 30, 28, 28, 28, 28, 28, 28, 28, 28, 28,
		6, 10, 10, 12, 13, 6, 8, 11, 10, 10, 8, 11, 8, 6, 6, 6,
		5, 5, 5, 6, 6, 6, 6, 6, 6, 6, 7, 8, 15, 6, 12, 10,
		13, 6, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7, 7,
		7, 7, 7, 7, 7, 7, 7, 7, 8, 7, 8, 13, 19, 13, 14, 6,
		15, 5, 6, 5, 6, 5, 6, 6, 6, 5, 7, 7, 6, 6, 6, 5,
		6, 7, 6, 5, 5, 6, 7, 7, 7, 7, 7, 15, 11, 14, 13, 28,
		20, 22, 20, 20, 22, 22, 22, 23, 22, 23, 23, 23, 23, 23, 24, 23,
		24, 24, 22, 23, 24, 23, 23, 23, 23, 21, 22, 23, 22, 23, 23, 24,
		22, 21, 20, 22, 22, 23, 23, 21, 23, 22, 22, 24, 21, 22, 23, 23,
		21, 21, 22, 21, 23, 22, 23, 23, 20, 22, 22, 22, 23, 22, 22, 23,
		26, 26, 20, 19, 22, 23, 22, 25, 26, 26, 26, 27, 27, 26, 24, 25,
		19, 21, 26, 27, 27, 26, 27, 24, 21, 21, 26, 26, 28, 27, 27, 27,
		20, 24, 20, 21, 22, 21, 21, 23, 22, 22, 25, 25, 24, 24, 26, 23,
		26, 27, 26, 26, 27, 27, 27, 27, 27, 28, 27, 27, 27, 27, 27, 26,
		30};

	/* By length: the codes of that length are those from _first, below _limit once both are taken to
	   30 bits, and their symbols start at _at in _symbols. */
	struct decoding_table final {

			using self = decoding_table;

			ca::u32 _first[LONGEST + 1U];
			ca::u32 _limit[LONGEST + 1U];
			ca::u16 _at[LONGEST + 1U];
			ca::u16 _symbols[SYMBOLS];

			consteval decoding_table(void) noexcept
			: _first{}, _limit{}, _at{}, _symbols{} {

				ca::u32 code = 0U;
				ca::u16 count = 0U;
				for (ca::u32 length = SHORTEST; length <= LONGEST; ++length) {
					_first[length] = code;
					   _at[length] = count;
					for (ca::usz symbol = 0U; symbol < SYMBOLS; ++symbol) {
						if (LENGTHS[symbol] != length)
							continue;
						_symbols[count++] = static_cast<ca::u16>(symbol);
						++code;
					}
					_limit[length] = code << (LONGEST - length);
					code <<= 1U;
				}
			}

	}; // struct decoding_table

	constexpr decoding_table TABLE{};
	static_assert(TABLE._limit[LONGEST] == 1U << LONGEST);

} // namespace


[[nodiscard]] auto ca::http::impl::huffman_decode(const ca::span<const ca::byte> code, char* const out, const ca::usz room, ca::usz& size) noexcept -> bool {

	ca::u64 held = 0U;
	ca::u32 count = 0U;
	size = 0U;
	for (const ca::byte b : code) {
		 held = (held << 8U | b) & 0xFFFFFFFFFFU;
		count += 8U;
		for (;;) {
			const ca::u32 next = static_cast<ca::u32>(count >= LONGEST ? held >> (count - LONGEST) : held << (LONGEST - count)) & ((1U << LONGEST) - 1U);
			ca::u32 length = SHORTEST;
			while (next >= TABLE._limit[length])
				++length;
			if (length > count)
				break;
			const ca::u16 symbol = TABLE._symbols[TABLE._at[length] + (next >> (LONGEST - length)) - TABLE._first[length]];
			if (symbol == SYMBOLS - 1U)
				return false;
			if (size < room)
				out[size] = static_cast<char>(symbol);
			++size;
			count -= length;
			if (count == 0U)
				break;
		}
	}
	const ca::u64 padding = (1U << count) - 1U;
	return count < 8U && (held & padding) == padding;
}
