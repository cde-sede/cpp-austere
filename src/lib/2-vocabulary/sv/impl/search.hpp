#ifndef ca_vocabulary_sv_impl_search_hpp
#define ca_vocabulary_sv_impl_search_hpp

#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/equal_units.hpp"
#include "1-primitives/memory/find_unit.hpp"
#include "1-primitives/text/is_character.hpp"
#include "2-vocabulary/sv/impl/two_way.hpp"
#include "2-vocabulary/sv/impl/unit_rank.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SV -----------------------------------------------------------------

	namespace sv {


		// -- SEARCH ---------------------------------------------------------

		namespace impl {

			/* @DOC What a failed comparison at one place costs a search, in units of text it could
			   have skipped instead, and how much of that it may spend per unit of text passed
			   before it changes its way. */
			inline constexpr ca::usz SEARCH_CALL = 8U;

			inline constexpr ca::usz SEARCH_SPENT_PER_UNIT = 3U;

			inline constexpr ca::usz SEARCH_SPENT_FREE = 256U;

			/* @DOC The first occurrence of the size units of pattern in [begin, end), or nullptr;
			   begin when size is 0. The rarest unit of the pattern, by unit_rank, is looked for
			   with find_unit, which passes over text a vector at a time, and the pattern
			   compared where it is found. When that pays too little, the unit being everywhere
			   or the comparisons failing late (a pattern of many a and one b in a text of a),
			   the rest is searched by two_way: the time is linear in the text whatever both
			   are, where comparing at every place is their product. */
			template <ca::is_character C>
			[[nodiscard]] constexpr auto search(const C* const begin, const C* const end, const C* const pattern, const ca::usz size) noexcept -> const C* {

				if (size == 0U)
					return begin;
				const ca::usz count = static_cast<ca::usz>(end - begin);
				if (size > count)
					return nullptr;
				if (size == 1U)
					return ca::find_unit(begin, pattern[0], count);

				ca::usz rare = 0U;
				for (ca::usz i = 1U; i < size && i < 256U; ++i) {
					if (ca::sv::impl::unit_rank(pattern[i]) < ca::sv::impl::unit_rank(pattern[rare]))
						rare = i;
				}
				const C* at = begin;
				const C* const last = end - size;
				ca::usz spent = 0U;
				while (at <= last) {
					const C* const hit = ca::find_unit(at + rare, pattern[rare], static_cast<ca::usz>(last - at) + 1U);
					if (hit == nullptr)
						return nullptr;
					const C* const candidate = hit - rare;
					if (candidate[0] == pattern[0] && candidate[size - 1U] == pattern[size - 1U]) {
						if (ca::equal_units(candidate, pattern, size))
							return candidate;
						spent += size;
					}
					spent += ca::sv::impl::SEARCH_CALL;
					   at = candidate + 1;
					if (spent > ca::sv::impl::SEARCH_SPENT_PER_UNIT * static_cast<ca::usz>(at - begin) + ca::sv::impl::SEARCH_SPENT_FREE) [[unlikely]] {
						const ca::usz left = static_cast<ca::usz>(end - at);
						const ca::usz found = ca::sv::impl::two_way<C, false>(at, left, pattern, size);
						return found == left ? nullptr : at + found;
					}
				}
				return nullptr;
			}

			/* @DOC The last occurrence of the size units of pattern in [begin, end), or nullptr; end
			   when size is 0. The pattern is compared at each place from the end where its last
			   unit is; when the comparisons fail late too often, the rest is searched by
			   two_way backwards: linear in the text as search is. */
			template <ca::is_character C>
			[[nodiscard]] constexpr auto search_last(const C* const begin, const C* const end, const C* const pattern, const ca::usz size) noexcept -> const C* {

				if (size == 0U)
					return end;
				const ca::usz count = static_cast<ca::usz>(end - begin);
				if (size > count)
					return nullptr;
				const C final = pattern[size - 1U];
				ca::usz spent = 0U;
				for (const C* at = end - size;; --at) {
					if (at[size - 1U] == final) {
						if (ca::equal_units(at, pattern, size))
							return at;
						spent += size;
						if (spent > ca::sv::impl::SEARCH_SPENT_PER_UNIT * static_cast<ca::usz>(end - size - at) + ca::sv::impl::SEARCH_SPENT_FREE) [[unlikely]] {
							const ca::usz left = static_cast<ca::usz>(at - begin) + size - 1U;
							if (left < size)
								return nullptr;
							const ca::usz found = ca::sv::impl::two_way<C, true>(begin + left - 1, left, pattern + size - 1, size);
							return found == left ? nullptr : begin + (left - size - found);
						}
					}
					if (at == begin)
						return nullptr;
				}
			}

		} // namespace impl

	} // namespace sv

} // namespace ca

#endif // ca_vocabulary_sv_impl_search_hpp
