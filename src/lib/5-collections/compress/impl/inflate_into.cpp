#include "1-primitives/bit/bit_reverse.hpp"
#include "1-primitives/hash/adler32.hpp"
#include "1-primitives/hash/crc32.hpp"
#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/trace/fail.hpp"
#include "5-collections/compress/impl/deflate_codes.hpp"
#include "5-collections/compress/impl/inflate_into.hpp"


namespace {

	constexpr ca::u32 LITERAL_ROOT = 10U;
	constexpr ca::u32 DISTANCE_ROOT = 8U;
	constexpr ca::u32 LENGTH_ROOT = 7U;
	constexpr ca::usz LITERAL_SYMBOLS = 288U;
	constexpr ca::usz DISTANCE_SYMBOLS = 32U;
	constexpr ca::usz LENGTH_SYMBOLS = 19U;

	/* Room for the root table and every second-level table a complete code can need: a table of
	   2^s entries holds s + 1 codes at least. */
	constexpr ca::usz LITERAL_ENTRIES = 1024U + 1536U;
	constexpr ca::usz DISTANCE_ENTRIES = 256U + 512U;
	constexpr ca::usz LENGTH_ENTRIES = 128U;

	/* A table entry: the bits to consume in the low byte, 0 where no code leads; then either a
	   symbol in the high half, or SUBTABLE, the low byte being the bits that index a second-level
	   table and the high half where it starts. */
	constexpr ca::u32 SUBTABLE = 0x100U;

	[[nodiscard]] auto corrupt(const ca::sv::str message, const ca::source_location where = ca::source_location::current()) noexcept -> ca::failure<ca::error> {
		return ca::trace::fail(ca::errc::protocol_error, message, where);
	}

	/* The compressed bytes, read as bits from the low end of each byte. */
	struct bit_reader final {

			using self = bit_reader;

			const ca::byte* _at;
			const ca::byte* _end;
			ca::u64 _bits;
			ca::u32 _count;

			/* 57 bits or more in _bits, or all that is left. */
			auto refill(void) noexcept -> void {
				while (_count <= 56U && _at != _end) {
					 _bits |= static_cast<ca::u64>(*_at++) << _count;
					_count += 8U;
				}
			}

			[[nodiscard]] auto peek(const ca::u32 count) const noexcept -> ca::u32 {
				return static_cast<ca::u32>(_bits & ((ca::u64{1U} << count) - 1U));
			}

			auto drop(const ca::u32 count) noexcept -> void {

				 _bits >>= count;
				_count -= count;
			}

			[[nodiscard]] auto take(const ca::u32 count) noexcept -> ca::u32 {

				const ca::u32 value = this->peek(count);
				this->drop(count);
				return value;
			}

			/* Back to whole bytes: the bits of a byte begun are dropped, the bytes read ahead are
			   given back. */
			auto align(void) noexcept -> void {

				  _at -= _count / 8U;
				 _bits = 0U;
				_count = 0U;
			}

			[[nodiscard]] auto left(void) const noexcept -> ca::usz {
				return static_cast<ca::usz>(_end - _at);
			}

	}; // struct bit_reader

	/* The block of the sink and how much of it is written. */
	struct output final {

			using self = output;

			ca::impl::byte_sink _sink;
			ca::byte* _data;
			ca::usz _capacity;
			ca::usz _size;
			ca::usz _limit;

			[[nodiscard]] auto grow(const ca::usz more) noexcept -> ca::result<void> {

				if (more > _limit - _size) [[unlikely]]
					return ca::trace::fail(ca::errc::no_space, "inflate: the data is longer than the limit");
				const ca::usz needed = _size + more;
				ca::usz target = _capacity < _limit / 2U ? _capacity * 2U : _limit;
				if (target < needed)
					target = needed;
				if (target < 256U && _limit >= 256U)
					target = 256U;
				const auto block = _sink._grow(_sink._context, target);
				if (!block) [[unlikely]]
					return block.propagate();
				    _data = block->data();
				_capacity = block->size();
				return {};
			}

			[[nodiscard]] auto reserve(const ca::usz more) noexcept -> ca::result<void> {

				if (more <= _capacity - _size) [[likely]]
					return {};
				return this->grow(more);
			}

	}; // struct output

	/* Fills table for the canonical code whose symbols have these lengths, 0 for those without a
	   code: entries of root bits, then second-level tables for longer codes, capacity entries in
	   all. False for lengths no prefix code has: too many codes, or too few, which only a code of
	   one symbol, of one bit, may be (and not that of the code lengths). */
	[[nodiscard]] auto build_table(const ca::u8* const lengths, const ca::usz symbols, const ca::u32 root, ca::u32* const table, const ca::usz capacity, const bool may_be_incomplete) noexcept -> bool {

		ca::u16 remaining[16] = {};
		for (ca::usz symbol = 0U; symbol < symbols; ++symbol)
			++remaining[lengths[symbol]];
		remaining[0] = 0U;
		ca::u32 longest = 0U;
		ca::usz coded = 0U;
		int unused = 1;
		for (ca::u32 length = 1U; length <= 15U; ++length) {
			unused = unused * 2 - static_cast<int>(remaining[length]);
			if (unused < 0)
				return false;
			if (remaining[length] != 0U)
				longest = length;
			coded += remaining[length];
		}
		if (unused > 0 && coded != 0U && (longest != 1U || !may_be_incomplete))
			return false;

		ca::u16 next_code[16] = {};
		ca::u16 offsets[16] = {};
		for (ca::u32 length = 1U; length < 15U; ++length) {
			next_code[length + 1U] = static_cast<ca::u16>((next_code[length] + remaining[length]) << 1U);
			  offsets[length + 1U] = static_cast<ca::u16>(offsets[length] + remaining[length]);
		}
		ca::u16 sorted[LITERAL_SYMBOLS] = {};
		for (ca::usz symbol = 0U; symbol < symbols; ++symbol) {
			if (lengths[symbol] != 0U)
				sorted[offsets[lengths[symbol]]++] = static_cast<ca::u16>(symbol);
		}

		const ca::u32 root_size = 1U << root;
		for (ca::u32 slot = 0U; slot < root_size; ++slot)
			table[slot] = 0U;
		ca::usz used = root_size;
		ca::u32 prefix = ~0U;
		ca::u32 sub_start = 0U;
		ca::u32 sub_bits = 0U;
		for (ca::usz index = 0U; index < coded; ++index) {
			const ca::u32 symbol = sorted[index];
			const ca::u32 length = lengths[symbol];
			const ca::u32 reversed = static_cast<ca::u32>(ca::bit_reverse(next_code[length]++)) >> (16U - length);
			if (length <= root) {
				for (ca::u32 slot = reversed; slot < root_size; slot += 1U << length)
					table[slot] = symbol << 16U | length;
			}
			else {
				if ((reversed & (root_size - 1U)) != prefix) {
					       prefix = reversed & (root_size - 1U);
					     sub_bits = length - root;
					int room = 1 << sub_bits;
					while (sub_bits + root < longest) {
						room -= static_cast<int>(remaining[sub_bits + root]);
						if (room <= 0)
							break;
						++sub_bits;
						room *= 2;
					}
					if (used + (ca::usz{1U} << sub_bits) > capacity)
						return false;
					sub_start = static_cast<ca::u32>(used);
					    used += ca::usz{1U} << sub_bits;
					for (ca::u32 slot = 0U; slot < (1U << sub_bits); ++slot)
						table[sub_start + slot] = 0U;
					table[prefix] = sub_start << 16U | SUBTABLE | sub_bits;
				}
				for (ca::u32 slot = reversed >> root; slot < (1U << sub_bits); slot += 1U << (length - root))
					table[sub_start + slot] = symbol << 16U | (length - root);
			}
			--remaining[length];
		}
		return true;
	}

	/* The entry of the next code in the reader and, in its low byte, all the bits of that code; 0
	   when no code starts so. */
	[[nodiscard]] auto lookup(const bit_reader& in, const ca::u32* const table, const ca::u32 root) noexcept -> ca::u32 {

		const ca::u32 entry = table[in._bits & ((1U << root) - 1U)];
		if ((entry & SUBTABLE) == 0U) [[likely]]
			return entry;
		const ca::u32 second = table[(entry >> 16U) + ((in._bits >> root) & ((1U << (entry & 0xFFU)) - 1U))];
		if ((second & 0xFFU) == 0U)
			return 0U;
		return second + root;
	}

	/* The symbols of one block, up to its end symbol, with these tables. */
	[[nodiscard]] auto inflate_symbols(bit_reader& in, output& out, const ca::u32* const literals, const ca::u32* const distances) noexcept -> ca::result<void> {
		while (true) {
			in.refill();
			const ca::u32 entry = lookup(in, literals, LITERAL_ROOT);
			if ((entry & 0xFFU) == 0U) [[unlikely]]
				return corrupt("inflate: no such literal or length code");
			if ((entry & 0xFFU) > in._count) [[unlikely]]
				return corrupt("inflate: the data ends inside a block");
			in.drop(entry & 0xFFU);
			ca::u32 symbol = entry >> 16U;
			if (symbol < 256U) {
				if (out._size == out._capacity) [[unlikely]] {
					const auto grown = out.grow(1U);
					if (!grown) [[unlikely]]
						return grown;
				}
				out._data[out._size++] = static_cast<ca::byte>(symbol);
				continue;
			}
			if (symbol == 256U)
				return {};
			symbol -= 257U;
			if (symbol >= 29U) [[unlikely]]
				return corrupt("inflate: no such length");
			if (ca::impl::LENGTH_EXTRA[symbol] > in._count) [[unlikely]]
				return corrupt("inflate: the data ends inside a block");
			const ca::usz length = ca::impl::LENGTH_BASE[symbol] + in.take(ca::impl::LENGTH_EXTRA[symbol]);

			const ca::u32 far = lookup(in, distances, DISTANCE_ROOT);
			if ((far & 0xFFU) == 0U) [[unlikely]]
				return corrupt("inflate: no such distance code");
			if ((far & 0xFFU) > in._count) [[unlikely]]
				return corrupt("inflate: the data ends inside a block");
			in.drop(far & 0xFFU);
			const ca::u32 slot = far >> 16U;
			if (slot >= 30U) [[unlikely]]
				return corrupt("inflate: no such distance");
			if (ca::impl::DISTANCE_EXTRA[slot] > in._count) [[unlikely]]
				return corrupt("inflate: the data ends inside a block");
			const ca::usz distance = ca::impl::DISTANCE_BASE[slot] + in.take(ca::impl::DISTANCE_EXTRA[slot]);
			if (distance > out._size) [[unlikely]]
				return corrupt("inflate: a distance reaches before the data");

			const auto reserved = out.reserve(length);
			if (!reserved) [[unlikely]]
				return reserved;
			ca::byte* const to = out._data + out._size;
			const ca::byte* const from = to - distance;
			if (distance >= length)
				ca::copy_bytes(to, from, length);
			else {
				for (ca::usz i = 0U; i < length; ++i)
					to[i] = from[i];
			}
			out._size += length;
		}
	}

	[[nodiscard]] auto inflate_stored(bit_reader& in, output& out) noexcept -> ca::result<void> {

		in.align();
		if (in.left() < 4U) [[unlikely]]
			return corrupt("inflate: the data ends inside a stored block");
		const ca::usz length = static_cast<ca::usz>(in._at[0]) | static_cast<ca::usz>(in._at[1]) << 8U;
		const ca::usz inverse = static_cast<ca::usz>(in._at[2]) | static_cast<ca::usz>(in._at[3]) << 8U;
		if ((length ^ inverse) != 0xFFFFU) [[unlikely]]
			return corrupt("inflate: the two lengths of a stored block disagree");
		in._at += 4;
		if (in.left() < length) [[unlikely]]
			return corrupt("inflate: the data ends inside a stored block");
		const auto reserved = out.reserve(length);
		if (!reserved) [[unlikely]]
			return reserved;
		ca::copy_bytes(out._data + out._size, in._at, length);
		out._size += length;
		  in._at += length;
		return {};
	}

	[[nodiscard]] auto inflate_fixed(bit_reader& in, output& out) noexcept -> ca::result<void> {

		ca::u8 lengths[LITERAL_SYMBOLS + DISTANCE_SYMBOLS] = {};
		for (ca::usz symbol = 0U; symbol < LITERAL_SYMBOLS; ++symbol)
			lengths[symbol] = ca::impl::fixed_length(static_cast<ca::u16>(symbol));
		for (ca::usz symbol = 0U; symbol < DISTANCE_SYMBOLS; ++symbol)
			lengths[LITERAL_SYMBOLS + symbol] = 5U;
		ca::u32 literals[LITERAL_ENTRIES];
		ca::u32 distances[DISTANCE_ENTRIES];
		if (!build_table(lengths, LITERAL_SYMBOLS, LITERAL_ROOT, literals, LITERAL_ENTRIES, false)
			|| !build_table(lengths + LITERAL_SYMBOLS, DISTANCE_SYMBOLS, DISTANCE_ROOT, distances, DISTANCE_ENTRIES, false)) [[unlikely]]
			return corrupt("inflate: fixed codes");
		return inflate_symbols(in, out, literals, distances);
	}

	[[nodiscard]] auto inflate_dynamic(bit_reader& in, output& out) noexcept -> ca::result<void> {

		in.refill();
		if (in._count < 14U) [[unlikely]]
			return corrupt("inflate: the data ends inside a block header");
		const ca::usz literal_count = 257U + in.take(5U);
		const ca::usz distance_count = 1U + in.take(5U);
		const ca::usz length_count = 4U + in.take(4U);
		if (literal_count > 286U || distance_count > 30U) [[unlikely]]
			return corrupt("inflate: too many codes in a block header");

		ca::u8 lengths[LITERAL_SYMBOLS + DISTANCE_SYMBOLS] = {};
		for (ca::usz i = 0U; i < length_count; ++i) {
			in.refill();
			if (in._count < 3U) [[unlikely]]
				return corrupt("inflate: the data ends inside a block header");
			lengths[ca::impl::CODE_LENGTH_ORDER[i]] = static_cast<ca::u8>(in.take(3U));
		}
		ca::u32 length_table[LENGTH_ENTRIES];
		if (!build_table(lengths, LENGTH_SYMBOLS, LENGTH_ROOT, length_table, LENGTH_ENTRIES, false)) [[unlikely]]
			return corrupt("inflate: the code of the code lengths is no prefix code");

		for (ca::usz i = 0U; i < LENGTH_SYMBOLS; ++i)
			lengths[i] = 0U;
		const ca::usz total = literal_count + distance_count;
		for (ca::usz at = 0U; at < total;) {
			in.refill();
			const ca::u32 entry = lookup(in, length_table, LENGTH_ROOT);
			if ((entry & 0xFFU) == 0U) [[unlikely]]
				return corrupt("inflate: no such code length code");
			if ((entry & 0xFFU) > in._count) [[unlikely]]
				return corrupt("inflate: the data ends inside a block header");
			in.drop(entry & 0xFFU);
			const ca::u32 symbol = entry >> 16U;
			if (symbol < 16U) {
				lengths[at++] = static_cast<ca::u8>(symbol);
				continue;
			}
			const ca::u32 extra = symbol == 16U ? 2U : symbol == 17U ? 3U : 7U;
			if (extra > in._count) [[unlikely]]
				return corrupt("inflate: the data ends inside a block header");
			const ca::usz repeat = (symbol == 16U ? 3U : symbol == 17U ? 3U : 11U) + in.take(extra);
			if (symbol == 16U && at == 0U) [[unlikely]]
				return corrupt("inflate: a code length repeats nothing");
			if (repeat > total - at) [[unlikely]]
				return corrupt("inflate: more code lengths than codes");
			const ca::u8 value = symbol == 16U ? lengths[at - 1U] : ca::u8{0U};
			for (ca::usz i = 0U; i < repeat; ++i)
				lengths[at++] = value;
		}
		if (lengths[256] == 0U) [[unlikely]]
			return corrupt("inflate: a block without an end code");

		ca::u8 far[DISTANCE_SYMBOLS] = {};
		for (ca::usz i = 0U; i < distance_count; ++i)
			far[i] = lengths[literal_count + i];
		for (ca::usz i = literal_count; i < LITERAL_SYMBOLS + DISTANCE_SYMBOLS; ++i)
			lengths[i] = 0U;
		ca::u32 literals[LITERAL_ENTRIES];
		ca::u32 distances[DISTANCE_ENTRIES];
		if (!build_table(lengths, LITERAL_SYMBOLS, LITERAL_ROOT, literals, LITERAL_ENTRIES, true)) [[unlikely]]
			return corrupt("inflate: the literal and length code is no prefix code");
		if (!build_table(far, DISTANCE_SYMBOLS, DISTANCE_ROOT, distances, DISTANCE_ENTRIES, true)) [[unlikely]]
			return corrupt("inflate: the distance code is no prefix code");
		return inflate_symbols(in, out, literals, distances);
	}

	/* One DEFLATE stream, to its final block; the reader is left on the byte after it. */
	[[nodiscard]] auto inflate_stream(bit_reader& in, output& out) noexcept -> ca::result<void> {
		while (true) {
			in.refill();
			if (in._count < 3U) [[unlikely]]
				return corrupt("inflate: the data ends before its final block");
			const bool final = in.take(1U) != 0U;
			const ca::u32 kind = in.take(2U);
			const ca::result<void> done = kind == 0U ? inflate_stored(in, out) : kind == 1U ? inflate_fixed(in, out)
				: kind == 2U ? inflate_dynamic(in, out) : ca::result<void>{corrupt("inflate: no such kind of block")};
			if (!done) [[unlikely]]
				return done;
			if (final) {
				in.align();
				return {};
			}
		}
	}

	[[nodiscard]] auto little_endian_32(const ca::byte* const at) noexcept -> ca::u32 {
		return static_cast<ca::u32>(at[0]) | static_cast<ca::u32>(at[1]) << 8U | static_cast<ca::u32>(at[2]) << 16U | static_cast<ca::u32>(at[3]) << 24U;
	}

	/* Past the header of a gzip member: its fixed ten bytes, then what its flags announce. */
	[[nodiscard]] auto skip_gzip_header(bit_reader& in) noexcept -> ca::result<void> {

		if (in.left() < 10U || in._at[0] != 0x1FU || in._at[1] != 0x8BU) [[unlikely]]
			return corrupt("inflate: not gzip data");
		if (in._at[2] != 8U || (in._at[3] & 0xE0U) != 0U) [[unlikely]]
			return corrupt("inflate: a gzip header of an unknown kind");
		const ca::u32 flags = in._at[3];
		in._at += 10;
		if ((flags & 4U) != 0U) {
			if (in.left() < 2U) [[unlikely]]
				return corrupt("inflate: the data ends inside a gzip header");
			const ca::usz extra = static_cast<ca::usz>(in._at[0]) | static_cast<ca::usz>(in._at[1]) << 8U;
			if (in.left() < 2U + extra) [[unlikely]]
				return corrupt("inflate: the data ends inside a gzip header");
			in._at += 2U + extra;
		}
		for (const ca::u32 text : {8U, 16U}) {
			if ((flags & text) == 0U)
				continue;
			while (in._at != in._end && *in._at != 0U)
				++in._at;
			if (in._at == in._end) [[unlikely]]
				return corrupt("inflate: the data ends inside a gzip header");
			++in._at;
		}
		if ((flags & 2U) != 0U) {
			if (in.left() < 2U) [[unlikely]]
				return corrupt("inflate: the data ends inside a gzip header");
			in._at += 2;
		}
		return {};
	}

} // namespace


[[nodiscard]] auto ca::impl::inflate_into(const ca::span<const ca::byte> input, const ca::compress::wrapper wrapper, const ca::usz limit, const ca::impl::byte_sink sink) noexcept -> ca::result<ca::usz> {

	bit_reader in{input.data(), input.data() + input.size(), 0U, 0U};
	output out{sink, nullptr, 0U, 0U, limit};

	ca::usz guess = input.size() < limit / 4U ? input.size() * 4U : limit;
	if (wrapper == ca::compress::wrapper::gzip && input.size() >= 18U) {
		const ca::usz announced = little_endian_32(input.data() + input.size() - 4U);
		if (announced <= limit && announced / 1032U <= input.size())
			guess = announced;
	}
	if (guess != 0U) {
		const auto block = sink._grow(sink._context, guess);
		if (!block) [[unlikely]]
			return block.propagate();
		    out._data = block->data();
		out._capacity = block->size();
	}

	if (wrapper == ca::compress::wrapper::none) {
		const auto done = inflate_stream(in, out);
		if (!done) [[unlikely]]
			return done.propagate();
	}
	else if (wrapper == ca::compress::wrapper::zlib) {
		if (in.left() < 2U || (in._at[0] & 0x0FU) != 8U || (in._at[0] >> 4U) > 7U
			|| (static_cast<ca::u32>(in._at[0]) * 256U + in._at[1]) % 31U != 0U) [[unlikely]]
			return corrupt("inflate: not zlib data");
		if ((in._at[1] & 0x20U) != 0U) [[unlikely]]
			return ca::trace::fail(ca::errc::not_supported, "inflate: zlib data that needs a preset dictionary");
		in._at += 2;
		const auto done = inflate_stream(in, out);
		if (!done) [[unlikely]]
			return done.propagate();
		if (in.left() < 4U) [[unlikely]]
			return corrupt("inflate: the data ends before its checksum");
		const ca::u32 expected = static_cast<ca::u32>(in._at[0]) << 24U | static_cast<ca::u32>(in._at[1]) << 16U | static_cast<ca::u32>(in._at[2]) << 8U
			| static_cast<ca::u32>(in._at[3]);
		if (ca::adler32(out._data, out._size) != expected) [[unlikely]]
			return corrupt("inflate: the Adler-32 of the data is not the one announced");
		in._at += 4;
	}
	else {
		do {
			const ca::usz start = out._size;
			const auto skipped = skip_gzip_header(in);
			if (!skipped) [[unlikely]]
				return skipped.propagate();
			const auto done = inflate_stream(in, out);
			if (!done) [[unlikely]]
				return done.propagate();
			if (in.left() < 8U) [[unlikely]]
				return corrupt("inflate: the data ends before its checksum");
			if (ca::crc32(out._data + start, out._size - start) != little_endian_32(in._at)) [[unlikely]]
				return corrupt("inflate: the CRC-32 of the data is not the one announced");
			if (static_cast<ca::u32>(out._size - start) != little_endian_32(in._at + 4)) [[unlikely]]
				return corrupt("inflate: the length of the data is not the one announced");
			in._at += 8;
		} while (in.left() != 0U);
	}
	if (in.left() != 0U) [[unlikely]]
		return corrupt("inflate: bytes after the end of the data");
	return out._size;
}
