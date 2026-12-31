#ifndef ca_collections_array_impl_merge_sort_hpp
#define ca_collections_array_impl_merge_sort_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/relocate_n.hpp"
#include "2-vocabulary/impl/insertion_sort.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- MERGE SORT ---------------------------------------------------------

	namespace impl {

		/* @DOC Runs of this many elements are sorted by insertion before the merges; a range no
		   longer needs no scratch. */
		inline constexpr ca::usz MERGE_RUN = 16U;

		/* @DOC Merges the sorted runs [first, middle) and [middle, last) in place, left first among
		   equivalent elements. The shorter run is relocated to scratch, uninitialized room for
		   that many elements, and merged back from the side it left: forwards for the left one,
		   backwards for the right one. Nothing moves when the runs are already in order. */
		template <typename T, typename F>
		auto merge_runs(T* first, T* const middle, T* const last, T* const scratch, F& less) noexcept -> void {

			if (!less(*middle, *(middle - 1)))
				return;
			while (!less(*middle, *first))
				++first;
			const ca::usz left = static_cast<ca::usz>(middle - first);
			const ca::usz right = static_cast<ca::usz>(last - middle);
			if (left <= right) {
				ca::relocate_n(first, left, scratch);
				T* from = scratch;
				T* const end = scratch + left;
				T* other = middle;
				T* to = first;
				while (from != end && other != last) {
					if (less(*other, *from))
						ca::relocate_n(other++, 1U, to++);
					else
						ca::relocate_n(from++, 1U, to++);
				}
				ca::relocate_n(from, static_cast<ca::usz>(end - from), to);
			}
			else {
				ca::relocate_n(middle, right, scratch);
				T* from = scratch + right;
				T* other = middle;
				T* to = last;
				while (from != scratch && other != first) {
					if (less(*(from - 1), *(other - 1)))
						ca::relocate_n(--other, 1U, --to);
					else
						ca::relocate_n(--from, 1U, --to);
				}
				const ca::usz rest = static_cast<ca::usz>(from - scratch);
				ca::relocate_n(scratch, rest, to - rest);
			}
		}

		/* @DOC Sorts data[0, size) by less, stable, in O(n log n): runs of MERGE_RUN elements
		   sorted by insertion, then merged in pairs, twice as long each pass. scratch is
		   uninitialized room for size / 2 elements. */
		template <typename T, typename F>
		auto merge_sort(T* const data, const ca::usz size, T* const scratch, F& less) noexcept -> void {

			for (ca::usz at = 0U; at < size; at += ca::impl::MERGE_RUN)
				ca::impl::insertion_sort(data + at, data + (size - at < ca::impl::MERGE_RUN ? size : at + ca::impl::MERGE_RUN), less);
			for (ca::usz width = ca::impl::MERGE_RUN; width < size; width *= 2U) {
				for (ca::usz at = 0U; at < size && size - at > width; at += 2U * width)
					ca::impl::merge_runs(data + at, data + at + width, data + (size - at < 2U * width ? size : at + 2U * width), scratch, less);
			}
		}

	} // namespace impl

} // namespace ca

#endif // ca_collections_array_impl_merge_sort_hpp
