// expect: exit 0
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/sv/impl/search.hpp"
#include "2-vocabulary/sv/impl/two_way.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "2-vocabulary/sv/u16.hpp"
#include "2-vocabulary/sv/u32.hpp"

static constexpr ca::usz NONE = ~ca::usz{0U};

// What find and find_last must give: the pattern compared at every place.
[[nodiscard]] static constexpr auto first_at(const ca::sv::str text, const ca::sv::str pattern) noexcept -> ca::usz {

	for (ca::usz at = 0U; at + pattern.size() <= text.size(); ++at) {
		ca::usz i = 0U;
		while (i < pattern.size() && text[at + i] == pattern[i])
			++i;
		if (i == pattern.size())
			return at;
	}
	return NONE;
}

[[nodiscard]] static constexpr auto last_at(const ca::sv::str text, const ca::sv::str pattern) noexcept -> ca::usz {

	for (ca::usz at = text.size() + 1U; at != 0U; --at) {
		if (at - 1U + pattern.size() > text.size())
			continue;
		ca::usz i = 0U;
		while (i < pattern.size() && text[at - 1U + i] == pattern[i])
			++i;
		if (i == pattern.size())
			return at - 1U;
	}
	return NONE;
}

// find, find_last and both directions of two_way, each against the comparison at every place.
[[nodiscard]] static constexpr auto agrees(const ca::sv::str text, const ca::sv::str pattern) noexcept -> bool {

	const ca::usz first = first_at(text, pattern);
	const ca::usz last = last_at(text, pattern);
	if (text.find(pattern).value_or(NONE) != first || text.find_last(pattern).value_or(NONE) != last || text.contains(pattern) != (first != NONE))
		return false;
	if (pattern.empty() || text.empty())
		return true;
	const ca::usz forwards = ca::sv::impl::two_way<char, false>(text.data(), text.size(), pattern.data(), pattern.size());
	const ca::usz backwards = ca::sv::impl::two_way<char, true>(text.data() + text.size() - 1U, text.size(), pattern.data() + pattern.size() - 1U, pattern.size());
	if (forwards != (first == NONE ? text.size() : first))
		return false;
	return backwards == (last == NONE ? text.size() : text.size() - pattern.size() - last);
}

static_assert(agrees("abracadabra", "abra") && agrees("abracadabra", "cad") && agrees("aaaaaaaaaaaaaaaaaaaaab", "aaaab") && agrees("abababababababababab", "babb"));
static_assert(ca::sv::str{"a needle in a haystack with a needle"}.find("needle").value_or(NONE) == 2U);
static_assert(ca::sv::str{"a needle in a haystack with a needle"}.find_last("needle").value_or(NONE) == 30U);
static_assert(ca::sv::u16{u"été comme hiver, été"}.find(u"été").value_or(NONE) == 0U && ca::sv::u16{u"été comme hiver, été"}.find_last(u"été").value_or(NONE) == 17U);
static_assert(ca::sv::u32{U"日本語のテキスト、日本"}.find(U"テキスト").value_or(NONE) == 4U && !ca::sv::u32{U"日本語のテキスト"}.find(U"テキスと").has_value());

static char text[70000];
static char pattern[5000];
static ca::u32 state = 2463534242U;

[[nodiscard]] static auto next(void) noexcept -> ca::u32 {

	state ^= state << 13U;
	state ^= state >> 17U;
	state ^= state << 5U;
	return state;
}

auto main(void) -> int {
	// Every pattern of up to 6 units and every text of up to 11, over two letters: every period there is.
	for (ca::usz size = 0U; size <= 6U; ++size)
		for (ca::u32 bits = 0U; bits < (1U << size); ++bits) {
			for (ca::usz i = 0U; i < size; ++i)
				pattern[i] = static_cast<char>('a' + ((bits >> i) & 1U));
			for (ca::usz count = 0U; count <= 11U; ++count)
				for (ca::u32 other = 0U; other < (1U << count); ++other) {
					for (ca::usz i = 0U; i < count; ++i)
						text[i] = static_cast<char>('a' + ((other >> i) & 1U));
					if (!agrees(ca::sv::str{text, count}, ca::sv::str{pattern, size}))
						return 1;
				}
		}

	// Longer ones: random, taken from the text, one unit off, periodic, and the shapes that
	// make comparing at every place quadratic.
	for (ca::u32 round = 0U; round < 3000U; ++round) {
		const ca::u32 letters = 1U + next() % (next() % 4U == 0U ? 26U : 3U);
		const ca::usz count = next() % (next() % 8U == 0U ? 60000U : 600U);
		ca::usz size = next() % (next() % 8U == 0U ? 3000U : 40U);
		const ca::u32 kind = next() % 6U;
		for (ca::usz i = 0U; i < count; ++i)
			text[i] = static_cast<char>('a' + next() % letters);
		for (ca::usz i = 0U; i < size; ++i)
			pattern[i] = static_cast<char>('a' + next() % letters);
		if (kind == 1U && size != 0U && size <= count) {
			const ca::usz from = next() % (count - size + 1U);
			for (ca::usz i = 0U; i < size; ++i)
				pattern[i] = text[from + i];
			if (next() % 2U == 0U)
				pattern[next() % size] ^= 1;
		}
		else if (kind == 2U) {
			const ca::u32 period = 1U + next() % 7U;
			for (ca::usz i = 0U; i < count; ++i)
				text[i] = i % period == 0U ? 'b' : 'a';
			for (ca::usz i = 0U; i < size; ++i)
				pattern[i] = i % period == 0U ? 'b' : 'a';
			if (count != 0U)
				text[next() % count] = static_cast<char>('a' + next() % 3U);
		}
		else if (kind == 3U) {
			for (ca::usz i = 0U; i < count; ++i)
				text[i] = 'a';
			for (ca::usz i = 0U; i < size; ++i)
				pattern[i] = 'a';
			if (size != 0U)
				pattern[next() % 3U == 0U ? size - 1U : next() % 3U == 0U ? 0U : next() % size] = 'b';
			if (count != 0U && next() % 2U == 0U)
				text[next() % count] = 'b';
		}
		if (!agrees(ca::sv::str{text, count}, ca::sv::str{pattern, size}))
			return 2;
	}

	// The methods built on the search.
	const ca::sv::str repeated{"aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaab"};
	if (repeated.count("aaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaaab") != 1U || repeated.count("aaaaaaaaaa") != 10U || repeated.count("ab") != 1U)
		return 3;
	ca::usz pieces = 0U;
	ca::usz length = 0U;
	for (const ca::sv::str piece : ca::sv::str{"one, two, three,, four, "}.split(", ")) {
		++pieces;
		length += piece.size();
	}
	if (pieces != 5U || length != 16U)
		return 4;
	pieces = 0U;
	for (const ca::sv::str piece : repeated.split("aaaaaaaaaaaaaaaaaaaaaaaab")) {
		++pieces;
		length = piece.size();
	}
	if (pieces != 2U || length != 0U)
		return 5;
	const auto halves = ca::sv::str{"key => value => more"}.partition(" => ");
	const auto last_halves = ca::sv::str{"key => value => more"}.partition_last(" => ");
	if (!halves.found() || halves.before() != "key" || halves.after() != "value => more" || !last_halves.found() || last_halves.before() != "key => value" || last_halves.after() != "more")
		return 6;

	// A megabyte of a and a pattern that fails at its last unit everywhere: linear, so it ends.
	static char many[1U << 20U];
	static char late[1U << 12U];
	for (char& unit : many)
		unit = 'a';
	for (char& unit : late)
		unit = 'a';
	late[sizeof(late) - 1U] = 'b';
	const ca::sv::str all{many, sizeof(many)};
	if (all.find(ca::sv::str{late, sizeof(late)}).has_value())
		return 7;
	late[sizeof(late) - 1U] = 'a';
	late[0] = 'b';
	if (all.find_last(ca::sv::str{late, sizeof(late)}).has_value())
		return 8;
	many[sizeof(many) - 1U] = 'b';
	late[0] = 'a';
	late[sizeof(late) - 1U] = 'b';
	if (all.find(ca::sv::str{late, sizeof(late)}).value_or(NONE) != sizeof(many) - sizeof(late))
		return 9;
	many[0] = 'b';
	late[sizeof(late) - 1U] = 'a';
	late[0] = 'b';
	return all.find_last(ca::sv::str{late, sizeof(late)}).value_or(NONE) == 0U ? 0 : 10;
}
