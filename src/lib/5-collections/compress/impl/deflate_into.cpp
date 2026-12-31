#include "1-primitives/bit/bit_reverse.hpp"
#include "1-primitives/hash/adler32.hpp"
#include "1-primitives/hash/crc32.hpp"
#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/impl/intro_sort.hpp"
#include "5-collections/compress/impl/deflate_codes.hpp"
#include "5-collections/compress/impl/deflate_into.hpp"


namespace {

	constexpr ca::u32 WINDOW = 32768U;
	constexpr ca::u32 HASH_BITS = 15U;
	constexpr ca::usz BLOCK_SYMBOLS = 32768U;
	constexpr ca::usz SHORTEST_MATCH = 3U;
	constexpr ca::usz LONGEST_MATCH = 258U;

	/* How far a search goes: candidates tried, the length that ends it, the length past which the
	   next position is not tried for a longer match, and how far a match of three bytes may be
	   before literals are cheaper. */
	constexpr ca::u32 CHAIN_LIMIT = 64U;
	constexpr ca::usz GOOD_ENOUGH = 128U;
	constexpr ca::usz LAZY_BELOW = 32U;
	constexpr ca::usz SHORT_MATCH_REACH = 4096U;

	constexpr ca::usz LITERAL_SYMBOLS = 286U;
	constexpr ca::usz DISTANCE_SYMBOLS = 30U;
	constexpr ca::usz LENGTH_SYMBOLS = 19U;
	constexpr ca::u16 END_OF_BLOCK = 256U;

	/* The working memory: _head[h] is the position, plus one, of the last three bytes hashing to h
	   (its low 32 bits; 0 for none); _chain[p mod WINDOW] how far before p the one before it is (0
	   for none or too far); a symbol is a literal in _values with 0 in _distances, or a match length
	   and its distance. */
	struct workspace final {

			using self = workspace;

			ca::u32 _head[1U << HASH_BITS];
			ca::u16 _chain[WINDOW];
			ca::u16 _values[BLOCK_SYMBOLS];
			ca::u16 _distances[BLOCK_SYMBOLS];

	}; // struct workspace

	static_assert(sizeof(workspace) == ca::impl::DEFLATE_SCRATCH && alignof(workspace) <= alignof(ca::u32));

	/* The length symbol, less 257, of every match length. */
	struct length_symbols final {

			using self = length_symbols;

			ca::u8 _of[LONGEST_MATCH + 1U];

			consteval length_symbols(void) noexcept
			: _of{} {

				for (ca::usz symbol = 0U; symbol < 29U; ++symbol) {
					const ca::usz last = symbol == 28U ? LONGEST_MATCH : ca::impl::LENGTH_BASE[symbol + 1U] - 1U;
					for (ca::usz length = ca::impl::LENGTH_BASE[symbol]; length <= last; ++length)
						_of[length] = static_cast<ca::u8>(symbol);
				}
				_of[LONGEST_MATCH] = 28U;
			}

	}; // struct length_symbols

	/* The distance symbol of every distance: _of[d - 1] up to 256, _of[256 + ((d - 1) >> 7)] past. */
	struct distance_symbols final {

			using self = distance_symbols;

			ca::u8 _of[512];

			consteval distance_symbols(void) noexcept
			: _of{} {
				for (ca::usz symbol = 0U; symbol < 30U; ++symbol) {
					const ca::usz last = symbol == 29U ? WINDOW : ca::impl::DISTANCE_BASE[symbol + 1U] - 1U;
					for (ca::usz distance = ca::impl::DISTANCE_BASE[symbol]; distance <= last; ++distance) {
						if (distance <= 256U)
							_of[distance - 1U] = static_cast<ca::u8>(symbol);
						else
							_of[256U + ((distance - 1U) >> 7U)] = static_cast<ca::u8>(symbol);
					}
				}
			}

	}; // struct distance_symbols

	constexpr length_symbols LENGTH_SYMBOL{};
	constexpr distance_symbols DISTANCE_SYMBOL{};

	[[nodiscard]] auto distance_symbol(const ca::usz distance) noexcept -> ca::u32 {
		return distance <= 256U ? DISTANCE_SYMBOL._of[distance - 1U] : DISTANCE_SYMBOL._of[256U + ((distance - 1U) >> 7U)];
	}

	/* The block of the sink, written a bit at a time from the low end of each byte. */
	struct bit_writer final {

			using self = bit_writer;

			ca::impl::byte_sink _sink;
			ca::byte* _data;
			ca::usz _capacity;
			ca::usz _size;
			ca::u64 _bits;
			ca::u32 _count;

			/* Room for more bytes, and the eight a put may write ahead. */
			[[nodiscard]] auto reserve(const ca::usz more) noexcept -> ca::result<void> {

				if (more + 8U <= _capacity - _size) [[likely]]
					return {};
				const ca::usz needed = _size + more + 8U;
				const auto block = _sink._grow(_sink._context, needed > _capacity * 2U ? needed : _capacity * 2U);
				if (!block) [[unlikely]]
					return block.propagate();
				    _data = block->data();
				_capacity = block->size();
				return {};
			}

			/* The low count bits of value, 16 at most, in room reserved before. */
			auto put(const ca::u32 value, const ca::u32 count) noexcept -> void {

				 _bits |= static_cast<ca::u64>(value) << _count;
				_count += count;
				if (_count >= 32U) {
					for (ca::u32 i = 0U; i < 4U; ++i)
						_data[_size + i] = static_cast<ca::byte>(_bits >> (8U * i));
					 _size += 4U;
					_bits >>= 32U;
					_count -= 32U;
				}
			}

			/* To a whole byte, the bits left over filled with zeros. */
			auto align(void) noexcept -> void {

				while (_count != 0U) {
					_data[_size++] = static_cast<ca::byte>(_bits);
					       _bits >>= 8U;
					       _count = _count > 8U ? _count - 8U : 0U;
				}
				_bits = 0U;
			}

			/* A byte, the writer aligned. */
			auto byte(const ca::u32 value) noexcept -> void {
				_data[_size++] = static_cast<ca::byte>(value);
			}

	}; // struct bit_writer

	/* A symbol and how often it occurs. */
	struct weighted final {

			using self = weighted;

			ca::u32 _weight;
			ca::u32 _symbol;

	}; // struct weighted

	/* Turns the weights of count symbols, two at least, in ascending order, into the depth of each
	   one's leaf in a Huffman tree, in place (Moffat and Katajainen). */
	auto leaf_depths(ca::u32* const depth, const int count) noexcept -> void {

		depth[0] += depth[1];
		int root = 0;
		int leaf = 2;
		for (int next = 1; next < count - 1; ++next) {
			if (leaf >= count || depth[root] < depth[leaf]) {
				  depth[next] = depth[root];
				depth[root++] = static_cast<ca::u32>(next);
			}
			else
				depth[next] = depth[leaf++];
			if (leaf >= count || (root < next && depth[root] < depth[leaf])) {
				 depth[next] += depth[root];
				depth[root++] = static_cast<ca::u32>(next);
			}
			else
				depth[next] += depth[leaf++];
		}
		depth[count - 2] = 0U;
		for (int next = count - 3; next >= 0; --next)
			depth[next] = depth[depth[next]] + 1U;
		int available = 1;
		int inner = 0;
		ca::u32 level = 0U;
		root = count - 2;
		for (int next = count - 1; available > 0;) {
			while (root >= 0 && depth[root] == level) {
				++inner;
				--root;
			}
			while (available > inner) {
				depth[next--] = level;
				--available;
			}
			available = 2 * inner;
			    inner = 0;
			++level;
		}
	}

	/* How many codes of each length, from the depths of count leaves: those deeper than limit are
	   brought to it, then shorter codes lengthened until the code fits again. */
	auto limit_lengths(const ca::u32* const depth, const ca::usz count, const ca::u32 limit, ca::u32* const codes_of) noexcept -> void {

		for (ca::usz i = 0U; i < count; ++i)
			++codes_of[depth[i] < limit ? depth[i] : limit];
		ca::u32 total = 0U;
		for (ca::u32 length = limit; length != 0U; --length)
			total += codes_of[length] << (limit - length);
		while (total > (1U << limit)) {
			--codes_of[limit];
			for (ca::u32 length = limit - 1U; length != 0U; --length) {
				if (codes_of[length] != 0U) {
					--codes_of[length];
					codes_of[length + 1U] += 2U;
					break;
				}
			}
			--total;
		}
	}

	/* The code lengths of a block header, runs folded as the format has it: 16 repeats the last
	   length 3 to 6 times, 17 and 18 stand for 3 to 10 and 11 to 138 zeros. Each of folded is a
	   symbol in its low byte and the bits that follow it in its high byte; counts gets how often
	   each symbol is used. Returns how many there are. */
	[[nodiscard]] auto fold_lengths(const ca::u8* const lengths, const ca::usz total, ca::u16* const folded, ca::u32* const counts) noexcept -> ca::usz {

		ca::usz folded_count = 0U;
		for (ca::usz at = 0U; at < total;) {
			const ca::u32 value = lengths[at];
			ca::usz run = 1U;
			while (at + run < total && lengths[at + run] == value)
				++run;
			at += run;
			bool repeats = false;
			while (run != 0U) {
				ca::u32 symbol = value;
				ca::usz taken = 1U;
				if (value == 0U && run >= 11U) {
					 taken = run < 138U ? run : 138U;
					symbol = 18U | static_cast<ca::u32>(taken - 11U) << 8U;
				}
				else if (value == 0U && run >= 3U) {
					 taken = run;
					symbol = 17U | static_cast<ca::u32>(taken - 3U) << 8U;
				}
				else if (repeats && run >= 3U) {
					 taken = run < 6U ? run : 6U;
					symbol = 16U | static_cast<ca::u32>(taken - 3U) << 8U;
				}
				folded[folded_count++] = static_cast<ca::u16>(symbol);
				++counts[symbol & 0xFFU];
				repeats = value != 0U;
				    run -= taken;
			}
		}
		return folded_count;
	}

	/* A prefix code: the length of each symbol's code, 0 without one, and its bits, first bit lowest. */
	struct prefix_code final {

			using self = prefix_code;

			ca::u8 _lengths[288];
			ca::u16 _codes[288];

			/* The canonical codes of _lengths. */
			auto assign(const ca::usz symbols) noexcept -> void {

				ca::u16 count[16] = {};
				for (ca::usz symbol = 0U; symbol < symbols; ++symbol)
					++count[_lengths[symbol]];
				count[0] = 0U;
				ca::u16 next[16] = {};
				for (ca::u32 length = 1U; length < 15U; ++length)
					next[length + 1U] = static_cast<ca::u16>((next[length] + count[length]) << 1U);
				for (ca::usz symbol = 0U; symbol < symbols; ++symbol) {
					const ca::u32 length = _lengths[symbol];
					_codes[symbol] = length == 0U ? ca::u16{0U} : static_cast<ca::u16>(ca::bit_reverse(next[length]++) >> (16U - length));
				}
			}

			/* The lengths of a code of least total length for these frequencies, none above limit,
			   and its codes; the rarest symbols get the longest. Two symbols at least get a code, so
			   that the code is complete: decoders refuse others. */
			auto build(ca::u32* const frequencies, const ca::usz symbols, const ca::u32 limit) noexcept -> void {

				weighted order[288];
				ca::usz used = 0U;
				for (ca::usz symbol = 0U; symbol < symbols && used < 2U; ++symbol)
					used += frequencies[symbol] != 0U ? 1U : 0U;
				for (ca::usz symbol = 0U; used < 2U; ++symbol) {
					if (frequencies[symbol] == 0U) {
						frequencies[symbol] = 1U;
						++used;
					}
				}
				used = 0U;
				for (ca::usz symbol = 0U; symbol < symbols; ++symbol) {
					_lengths[symbol] = 0U;
					if (frequencies[symbol] != 0U)
						order[used++] = weighted{frequencies[symbol], static_cast<ca::u32>(symbol)};
				}
				auto lighter = [](const weighted& a, const weighted& b) noexcept -> bool {
					return a._weight < b._weight || (a._weight == b._weight && a._symbol < b._symbol);
				};
				ca::impl::intro_sort(order, used, lighter);

				ca::u32 depth[288];
				for (ca::usz i = 0U; i < used; ++i)
					depth[i] = order[i]._weight;
				leaf_depths(depth, static_cast<int>(used));
				ca::u32 codes_of[16] = {};
				limit_lengths(depth, used, limit, codes_of);
				ca::usz at = used;
				for (ca::u32 length = 1U; length <= limit; ++length) {
					for (ca::u32 i = 0U; i < codes_of[length]; ++i)
						_lengths[order[--at]._symbol] = static_cast<ca::u8>(length);
				}
				this->assign(symbols);
			}

	}; // struct prefix_code

	/* The compressor: where it is in the input, the block it is gathering, where it writes. */
	struct deflater final {

			using self = deflater;

			workspace* _work;
			const ca::byte* _input;
			ca::usz _size;
			ca::usz _inserted;
			ca::usz _symbols;
			ca::usz _block_start;
			bit_writer _out;

			[[nodiscard]] auto hash(const ca::usz at) const noexcept -> ca::u32 {

				const ca::u32 three = static_cast<ca::u32>(_input[at]) | static_cast<ca::u32>(_input[at + 1U]) << 8U | static_cast<ca::u32>(_input[at + 2U]) << 16U;
				return (three * 0x9E37'79B1U) >> (32U - HASH_BITS);
			}

			/* Enters position at, the next not yet entered, in the hash chains; returns how far
			   before it the last position with the same hash is, 0 for none within the window. */
			auto insert(const ca::usz at) noexcept -> ca::u32 {

				_inserted = at + 1U;
				if (_size - at < SHORTEST_MATCH)
					return 0U;
				const ca::u32 slot = this->hash(at);
				const ca::u32 before = _work->_head[slot];
				const ca::u32 back = static_cast<ca::u32>(at + 1U) - before;
				const ca::u32 link = before == 0U || back > WINDOW ? 0U : back;
				        _work->_head[slot] = static_cast<ca::u32>(at + 1U);
				_work->_chain[at % WINDOW] = static_cast<ca::u16>(link == WINDOW ? 0U : link);
				return link;
			}

			/* The longest match for the bytes at `at` among the candidates of its chain: its length
			   in the low half, 0 for none worth taking, its distance in the high half. */
			[[nodiscard]] auto find(const ca::usz at) noexcept -> ca::u64 {

				ca::u32 back = this->insert(at);
				if (back == 0U)
					return 0U;
				const ca::byte* const here = _input + at;
				const ca::usz longest = _size - at < LONGEST_MATCH ? _size - at : LONGEST_MATCH;
				ca::usz best = SHORTEST_MATCH - 1U;
				ca::usz best_back = 0U;
				for (ca::u32 tries = CHAIN_LIMIT; tries != 0U; --tries) {
					const ca::byte* const there = here - back;
					if (there[best] == here[best] && there[0] == here[0] && there[1] == here[1]) {
						ca::usz length = 2U;
						while (length < longest && there[length] == here[length])
							++length;
						if (length > best) {
							     best = length;
							best_back = back;
							if (length >= GOOD_ENOUGH || length == longest)
								break;
						}
					}
					const ca::u32 next = _work->_chain[(at - back) % WINDOW];
					if (next == 0U || back + next > WINDOW)
						break;
					back += next;
				}
				if (best < SHORTEST_MATCH || (best == SHORTEST_MATCH && best_back > SHORT_MATCH_REACH))
					return 0U;
				return static_cast<ca::u64>(best_back) << 32U | best;
			}

			/* The bits of a block's symbols and of its end, with these codes. */
			auto put_symbols(const prefix_code& literals, const prefix_code& distances) noexcept -> void {

				for (ca::usz i = 0U; i < _symbols; ++i) {
					const ca::u32 value = _work->_values[i];
					const ca::u32 distance = _work->_distances[i];
					if (distance == 0U) {
						_out.put(literals._codes[value], literals._lengths[value]);
						continue;
					}
					const ca::u32 length_symbol = LENGTH_SYMBOL._of[value];
					_out.put(literals._codes[257U + length_symbol], literals._lengths[257U + length_symbol]);
					_out.put(value - ca::impl::LENGTH_BASE[length_symbol], ca::impl::LENGTH_EXTRA[length_symbol]);
					const ca::u32 far = distance_symbol(distance);
					_out.put(distances._codes[far], distances._lengths[far]);
					_out.put(distance - ca::impl::DISTANCE_BASE[far], ca::impl::DISTANCE_EXTRA[far]);
				}
				_out.put(literals._codes[END_OF_BLOCK], literals._lengths[END_OF_BLOCK]);
			}

			/* The bytes of the block as they are, in stored blocks of 65535 bytes at most. */
			[[nodiscard]] auto put_stored(const ca::usz end, const bool final) noexcept -> ca::result<void> {

				ca::usz at = _block_start;
				do {
					const ca::usz length = end - at < 65535U ? end - at : 65535U;
					const auto reserved = _out.reserve(length + 16U);
					if (!reserved) [[unlikely]]
						return reserved;
					_out.put(final && at + length == end ? 1U : 0U, 3U);
					_out.align();
					_out.byte(static_cast<ca::u32>(length) & 0xFFU);
					_out.byte(static_cast<ca::u32>(length) >> 8U);
					_out.byte(~static_cast<ca::u32>(length) & 0xFFU);
					_out.byte((~static_cast<ca::u32>(length) >> 8U) & 0xFFU);
					ca::copy_bytes(_out._data + _out._size, _input + at, length);
					_out._size += length;
					        at += length;
				} while (at != end);
				return {};
			}

			/* Writes the symbols gathered, which stand for the input up to end, as the cheapest of
			   the three kinds of block, and starts another. */
			[[nodiscard]] auto flush(const ca::usz end, const bool final) noexcept -> ca::result<void> {

				ca::u32 literal_counts[288] = {};
				ca::u32 distance_counts[32] = {};
				ca::u64 extra_bits = 0U;
				for (ca::usz i = 0U; i < _symbols; ++i) {
					if (_work->_distances[i] == 0U) {
						++literal_counts[_work->_values[i]];
						continue;
					}
					const ca::u32 length_symbol = LENGTH_SYMBOL._of[_work->_values[i]];
					const ca::u32 far = distance_symbol(_work->_distances[i]);
					++literal_counts[257U + length_symbol];
					++distance_counts[far];
					extra_bits += ca::impl::LENGTH_EXTRA[length_symbol] + ca::impl::DISTANCE_EXTRA[far];
				}
				literal_counts[END_OF_BLOCK] = 1U;

				prefix_code literals;
				prefix_code distances;
				literals.build(literal_counts, LITERAL_SYMBOLS, 15U);
				distances.build(distance_counts, DISTANCE_SYMBOLS, 15U);
				ca::usz literal_count = LITERAL_SYMBOLS;
				while (literal_count > 257U && literals._lengths[literal_count - 1U] == 0U)
					--literal_count;
				ca::usz distance_count = DISTANCE_SYMBOLS;
				while (distance_count > 1U && distances._lengths[distance_count - 1U] == 0U)
					--distance_count;

				ca::u8 lengths[288 + 32];
				for (ca::usz i = 0U; i < literal_count; ++i)
					lengths[i] = literals._lengths[i];
				for (ca::usz i = 0U; i < distance_count; ++i)
					lengths[literal_count + i] = distances._lengths[i];
				ca::u16 folded[288 + 32];
				ca::u32 length_counts[LENGTH_SYMBOLS] = {};
				const ca::usz folded_count = fold_lengths(lengths, literal_count + distance_count, folded, length_counts);
				prefix_code length_code;
				length_code.build(length_counts, LENGTH_SYMBOLS, 7U);
				ca::usz length_count = LENGTH_SYMBOLS;
				while (length_count > 4U && length_code._lengths[ca::impl::CODE_LENGTH_ORDER[length_count - 1U]] == 0U)
					--length_count;

				ca::u64 dynamic_bits = 3U + 14U + 3U * length_count + extra_bits;
				ca::u64 fixed_bits = 3U + extra_bits;
				for (ca::usz i = 0U; i < folded_count; ++i) {
					const ca::u32 symbol = folded[i] & 0xFFU;
					dynamic_bits += length_code._lengths[symbol] + (symbol == 16U ? 2U : symbol == 17U ? 3U : symbol == 18U ? 7U : 0U);
				}
				for (ca::usz symbol = 0U; symbol < LITERAL_SYMBOLS; ++symbol) {
					dynamic_bits += static_cast<ca::u64>(literal_counts[symbol]) * literals._lengths[symbol];
					  fixed_bits += static_cast<ca::u64>(literal_counts[symbol]) * ca::impl::fixed_length(static_cast<ca::u16>(symbol));
				}
				for (ca::usz symbol = 0U; symbol < DISTANCE_SYMBOLS; ++symbol) {
					dynamic_bits += static_cast<ca::u64>(distance_counts[symbol]) * distances._lengths[symbol];
					  fixed_bits += static_cast<ca::u64>(distance_counts[symbol]) * 5U;
				}
				const ca::u64 bytes = end - _block_start;
				const ca::u64 stored_bits = (bytes + 5U * (bytes / 65535U + 1U)) * 8U;

				ca::result<void> written{};
				if (stored_bits <= dynamic_bits && stored_bits <= fixed_bits)
					written = this->put_stored(end, final);
				else if (fixed_bits <= dynamic_bits) {
					written = _out.reserve(static_cast<ca::usz>(fixed_bits / 8U) + 16U);
					if (written) {
						prefix_code fixed;
						for (ca::usz symbol = 0U; symbol < 288U; ++symbol)
							fixed._lengths[symbol] = ca::impl::fixed_length(static_cast<ca::u16>(symbol));
						fixed.assign(288U);
						prefix_code fixed_distances;
						for (ca::usz symbol = 0U; symbol < 32U; ++symbol)
							fixed_distances._lengths[symbol] = 5U;
						fixed_distances.assign(32U);
						_out.put(final ? 3U : 2U, 3U);
						this->put_symbols(fixed, fixed_distances);
					}
				}
				else {
					written = _out.reserve(static_cast<ca::usz>(dynamic_bits / 8U) + 16U);
					if (written) {
						_out.put(final ? 5U : 4U, 3U);
						_out.put(static_cast<ca::u32>(literal_count - 257U), 5U);
						_out.put(static_cast<ca::u32>(distance_count - 1U), 5U);
						_out.put(static_cast<ca::u32>(length_count - 4U), 4U);
						for (ca::usz i = 0U; i < length_count; ++i)
							_out.put(length_code._lengths[ca::impl::CODE_LENGTH_ORDER[i]], 3U);
						for (ca::usz i = 0U; i < folded_count; ++i) {
							const ca::u32 symbol = folded[i] & 0xFFU;
							_out.put(length_code._codes[symbol], length_code._lengths[symbol]);
							if (symbol >= 16U)
								_out.put(static_cast<ca::u32>(folded[i]) >> 8U, symbol == 16U ? 2U : symbol == 17U ? 3U : 7U);
						}
						this->put_symbols(literals, distances);
					}
				}
				    _symbols = 0U;
				_block_start = end;
				return written;
			}

			/* One more symbol, standing for the input before `end`; the block is written once full. */
			[[nodiscard]] auto add(const ca::u32 value, const ca::u32 distance, const ca::usz end) noexcept -> ca::result<void> {

				   _work->_values[_symbols] = static_cast<ca::u16>(value);
				_work->_distances[_symbols] = static_cast<ca::u16>(distance);
				if (++_symbols < BLOCK_SYMBOLS) [[likely]]
					return {};
				return this->flush(end, false);
			}

			/* The whole input as blocks, the last one final. */
			[[nodiscard]] auto run(void) noexcept -> ca::result<void> {

				for (ca::usz at = 0U; at < _size;) {
					ca::u64 match = this->find(at);
					if (match == 0U) {
						const auto added = this->add(_input[at], 0U, at + 1U);
						if (!added) [[unlikely]]
							return added;
						++at;
						continue;
					}
					while ((match & 0xFFFF'FFFFU) < LAZY_BELOW && at + 1U < _size) {
						const ca::u64 later = this->find(at + 1U);
						if ((later & 0xFFFF'FFFFU) <= (match & 0xFFFF'FFFFU))
							break;
						const auto added = this->add(_input[at], 0U, at + 1U);
						if (!added) [[unlikely]]
							return added;
						++at;
						match = later;
					}
					const ca::usz length = static_cast<ca::usz>(match & 0xFFFF'FFFFU);
					while (_inserted < at + length)
						static_cast<void>(this->insert(_inserted));
					const auto added = this->add(static_cast<ca::u32>(length), static_cast<ca::u32>(match >> 32U), at + length);
					if (!added) [[unlikely]]
						return added;
					at += length;
				}
				return this->flush(_size, true);
			}

	}; // struct deflater

} // namespace


[[nodiscard]] auto ca::impl::deflate_into(const ca::span<const ca::byte> input, const ca::compress::wrapper wrapper, const ca::span<ca::byte> scratch, const ca::impl::byte_sink sink) noexcept -> ca::result<ca::usz> {

	workspace* const work = static_cast<workspace*>(static_cast<void*>(scratch.data()));
	for (ca::u32& head : work->_head)
		head = 0U;
	deflater state{work, input.data(), input.size(), 0U, 0U, 0U, bit_writer{sink, nullptr, 0U, 0U, 0U, 0U}};
	bit_writer& out = state._out;

	const auto reserved = out.reserve(input.size() / 2U + 64U);
	if (!reserved) [[unlikely]]
		return reserved.propagate();
	if (wrapper == ca::compress::wrapper::zlib) {
		out.byte(0x78U);
		out.byte(0x9CU);
	}
	else if (wrapper == ca::compress::wrapper::gzip) {
		for (const ca::u32 value : {0x1FU, 0x8BU, 8U, 0U, 0U, 0U, 0U, 0U, 0U, 255U})
			out.byte(value);
	}

	const auto done = state.run();
	if (!done) [[unlikely]]
		return done.propagate();
	const auto ended = out.reserve(16U);
	if (!ended) [[unlikely]]
		return ended.propagate();
	out.align();
	if (wrapper == ca::compress::wrapper::zlib) {
		const ca::u32 sum = ca::adler32(input.data(), input.size());
		for (ca::u32 shift = 32U; shift != 0U; shift -= 8U)
			out.byte((sum >> (shift - 8U)) & 0xFFU);
	}
	else if (wrapper == ca::compress::wrapper::gzip) {
		const ca::u32 sum = ca::crc32(input.data(), input.size());
		for (ca::u32 shift = 0U; shift < 32U; shift += 8U)
			out.byte((sum >> shift) & 0xFFU);
		for (ca::u32 shift = 0U; shift < 32U; shift += 8U)
			out.byte((static_cast<ca::u32>(input.size()) >> shift) & 0xFFU);
	}
	return out._size;
}
