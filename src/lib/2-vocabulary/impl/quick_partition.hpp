#ifndef ca_vocabulary_impl_quick_partition_hpp
#define ca_vocabulary_impl_quick_partition_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/move.hpp"
#include "1-primitives/utility/swap.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- QUICK PARTITION ----------------------------------------------------

	namespace impl {

		/* @DOC Orders the three elements: *a, *b, *c ascending by less. */
		template <typename T, typename F>
		constexpr auto sort_three(T* const a, T* const b, T* const c, F& less) noexcept -> void {

			if (less(*b, *a))
				ca::swap(*a, *b);
			if (less(*c, *b)) {
				ca::swap(*b, *c);
				if (less(*b, *a))
					ca::swap(*a, *b);
			}
		}

		/* @DOC Puts a pivot in *first, for a range of 8 elements or more: the median of the first,
		   middle and last ones, or of three such medians past 128 elements (Tukey's ninther).
		   An element not less than the pivot is left after it, which stops quick_partition's
		   first scan. */
		template <typename T, typename F>
		constexpr auto place_pivot(T* const first, T* const last, F& less) noexcept -> void {

			const ca::usz size = static_cast<ca::usz>(last - first);
			T* const middle = first + size / 2U;
			if (size > 128U) {
				ca::impl::sort_three(first, middle, last - 1, less);
				ca::impl::sort_three(first + 1, middle - 1, last - 2, less);
				ca::impl::sort_three(first + 2, middle + 1, last - 3, less);
				ca::impl::sort_three(middle - 1, middle, middle + 1, less);
				ca::swap(*first, *middle);
			}
			else
				ca::impl::sort_three(middle, first, last - 1, less);
		}

		/* @DOC Partitions [first, last) around the pivot place_pivot left in *first: elements less
		   than it, the pivot, then the others. Returns where the pivot is (pdqsort's
		   partition_right, Hoare's scans from both ends). */
		template <typename T, typename F>
		[[nodiscard]] constexpr auto quick_partition(T* const first, T* const last, F& less) noexcept -> T* {

			T pivot = ca::move(*first);
			T* low = first + 1;
			T* high = last - 1;
			while (less(*low, pivot))
				++low;
			if (low == first + 1) {
				while (low < high && !less(*high, pivot))
					--high;
			}
			else {
				while (!less(*high, pivot))
					--high;
			}
			while (low < high) {
				ca::swap(*low, *high);
				do
					++low;
				while (less(*low, pivot));
				do
					--high;
				while (!less(*high, pivot));
			}
			T* const place = low - 1;
			if (place != first)
				*first = ca::move(*place);
			*place = ca::move(pivot);
			return place;
		}

		/* @DOC The same when no element of [first, last) is less than the pivot in *first, as the
		   element before first tells: elements equal to it, the pivot, then the greater ones.
		   Returns where the pivot is: nothing up to there is left to sort, which is what keeps
		   ranges of few distinct values linear. */
		template <typename T, typename F>
		[[nodiscard]] constexpr auto quick_partition_equal(T* const first, T* const last, F& less) noexcept -> T* {

			T pivot = ca::move(*first);
			T* low = first + 1;
			T* high = last - 1;
			while (high != first && less(pivot, *high))
				--high;
			if (high == last - 1) {
				while (low < high && !less(pivot, *low))
					++low;
			}
			else {
				while (!less(pivot, *low))
					++low;
			}
			while (low < high) {
				ca::swap(*low, *high);
				do
					--high;
				while (less(pivot, *high));
				do
					++low;
				while (!less(pivot, *low));
			}
			if (high != first)
				*first = ca::move(*high);
			*high = ca::move(pivot);
			return high;
		}

	} // namespace impl

} // namespace ca

#endif // ca_vocabulary_impl_quick_partition_hpp
