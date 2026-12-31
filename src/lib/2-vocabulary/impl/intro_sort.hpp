#ifndef ca_vocabulary_impl_intro_sort_hpp
#define ca_vocabulary_impl_intro_sort_hpp

#include "1-primitives/bit/bit_width.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/impl/heap_sort.hpp"
#include "2-vocabulary/impl/insertion_sort.hpp"
#include "2-vocabulary/impl/quick_partition.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- INTRO SORT ---------------------------------------------------------

	namespace impl {

		/* @DOC Ranges up to this many elements are sorted by insertion. */
		inline constexpr ca::usz SORT_BY_INSERTION = 24U;

		/* @DOC Partitions a sort of size elements may nest before it turns to heap_sort: twice the
		   depth of a balanced quicksort. */
		[[nodiscard]] constexpr auto sort_budget(const ca::usz size) noexcept -> ca::usz {
			return 2U * static_cast<ca::usz>(ca::bit_width(size));
		}

		/* @DOC intro_sort on [first, last): leftmost says no element precedes first; otherwise
		   the one before it is a pivot already in place, not greater than any element here. */
		template <typename T, typename F>
		constexpr auto intro_sort_range(T* first, T* const last, F& less, ca::usz budget, bool leftmost) noexcept -> void {
			while (true) {
				if (static_cast<ca::usz>(last - first) <= ca::impl::SORT_BY_INSERTION) {
					ca::impl::insertion_sort(first, last, less);
					return;
				}
				if (budget == 0U) {
					ca::impl::heap_sort(first, static_cast<ca::usz>(last - first), less);
					return;
				}
				--budget;
				ca::impl::place_pivot(first, last, less);
				if (!leftmost && !less(*(first - 1), *first)) {
					first = ca::impl::quick_partition_equal(first, last, less) + 1;
					continue;
				}
				T* const pivot = ca::impl::quick_partition(first, last, less);
				ca::impl::intro_sort_range(first, pivot, less, budget, leftmost);
				    first = pivot + 1;
				 leftmost = false;
			}
		}

		/* @DOC Sorts data[0, size) by less, a strict weak order, in place and without allocation;
		   not stable. Quicksort on a median of three (of nine past 128 elements) with Hoare's
		   partition, runs of equal elements skipped as pdqsort does, insertion sort under 25
		   elements, and heap_sort for a range whose partitions nest too deep: O(n log n)
		   comparisons whatever the input, O(n) when few values are distinct, O(log n) stack. */
		template <typename T, typename F>
		constexpr auto intro_sort(T* const data, const ca::usz size, F& less) noexcept -> void {
			ca::impl::intro_sort_range(data, data + size, less, ca::impl::sort_budget(size), true);
		}

	} // namespace impl

} // namespace ca

#endif // ca_vocabulary_impl_intro_sort_hpp
