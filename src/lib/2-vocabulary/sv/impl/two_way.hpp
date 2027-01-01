#ifndef ca_vocabulary_sv_impl_two_way_hpp
#define ca_vocabulary_sv_impl_two_way_hpp

#include "1-primitives/integers/usz.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SV -----------------------------------------------------------------

	namespace sv {


		// -- TWO WAY --------------------------------------------------------

		namespace impl {

			/* @DOC Unit i of a sequence read forwards from its first unit, or backwards from its
			   last when B. */
			template <typename C, bool B>
			[[nodiscard]] constexpr auto unit_at(const C* const from, const ca::usz i) noexcept -> const C& {
				return B ? *(from - i) : from[i];
			}

			/* @DOC Where the greatest suffix of the size units of pattern starts, in the order of
			   the units or in the opposite one when inverted, and its period in period. */
			template <typename C, bool B>
			[[nodiscard]] constexpr auto greatest_suffix(const C* const pattern, const ca::usz size, const bool inverted, ca::usz& period) noexcept -> ca::usz {

				ca::usz suffix = 0U;
				ca::usz at = 0U;
				ca::usz run = 1U;
				period = 1U;
				while (at + run < size) {
					const C& candidate = ca::sv::impl::unit_at<C, B>(pattern, at + run);
					const C& held = ca::sv::impl::unit_at<C, B>(pattern, suffix + run - 1U);
					if (inverted ? held < candidate : candidate < held) {
						    at += run;
						   run = 1U;
						period = at + 1U - suffix;
					}
					else if (candidate == held) {
						if (run != period)
							++run;
						else {
							 at += period;
							run = 1U;
						}
					}
					else {
						suffix = at + 1U;
						    at = suffix;
						   run = 1U;
						period = 1U;
					}
				}
				return suffix;
			}

			/* @DOC The Two-Way search of Crochemore and Perrin: how far into the count units of text
			   the first occurrence of the size units of pattern starts, or count when there is
			   none; size is 1 at least. Backwards when B: text and pattern are then given by
			   their last units, and the occurrence found is the last one, its distance counted
			   from the end. At most 2 * count comparisons of units whatever the text and the
			   pattern, and no memory: the pattern is cut where its greatest suffix starts, the
			   right part is compared left to right and then the left part right to left, and a
			   mismatch moves the pattern past everything it has just read. */
			template <typename C, bool B>
			[[nodiscard]] constexpr auto two_way(const C* const text, const ca::usz count, const C* const pattern, const ca::usz size) noexcept -> ca::usz {

				if (size > count)
					return count;
				ca::usz period = 1U;
				ca::usz other_period = 1U;
				ca::usz cut = ca::sv::impl::greatest_suffix<C, B>(pattern, size, false, period);
				const ca::usz other_cut = ca::sv::impl::greatest_suffix<C, B>(pattern, size, true, other_period);
				if (other_cut > cut) {
					   cut = other_cut;
					period = other_period;
				}

				bool periodic = period + cut <= size;
				for (ca::usz i = 0U; periodic && i < cut; ++i)
					periodic = ca::sv::impl::unit_at<C, B>(pattern, i) == ca::sv::impl::unit_at<C, B>(pattern, i + period);

				const ca::usz last = count - size;
				if (periodic) {
					ca::usz known = 0U;
					for (ca::usz at = 0U; at <= last;) {
						ca::usz i = cut > known ? cut : known;
						while (i < size && ca::sv::impl::unit_at<C, B>(pattern, i) == ca::sv::impl::unit_at<C, B>(text, at + i))
							++i;
						if (i < size) {
							   at += i - cut + 1U;
							known = 0U;
							continue;
						}
						i = cut;
						while (i > known && ca::sv::impl::unit_at<C, B>(pattern, i - 1U) == ca::sv::impl::unit_at<C, B>(text, at + i - 1U))
							--i;
						if (i <= known)
							return at;
						   at += period;
						known = size - period;
					}
					return count;
				}

				const ca::usz shift = (cut > size - cut ? cut : size - cut) + 1U;
				for (ca::usz at = 0U; at <= last;) {
					ca::usz i = cut;
					while (i < size && ca::sv::impl::unit_at<C, B>(pattern, i) == ca::sv::impl::unit_at<C, B>(text, at + i))
						++i;
					if (i < size) {
						at += i - cut + 1U;
						continue;
					}
					i = cut;
					while (i != 0U && ca::sv::impl::unit_at<C, B>(pattern, i - 1U) == ca::sv::impl::unit_at<C, B>(text, at + i - 1U))
						--i;
					if (i == 0U)
						return at;
					at += shift;
				}
				return count;
			}

		} // namespace impl

	} // namespace sv

} // namespace ca

#endif // ca_vocabulary_sv_impl_two_way_hpp
