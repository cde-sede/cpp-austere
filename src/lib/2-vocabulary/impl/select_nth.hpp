#ifndef ca_vocabulary_impl_select_nth_hpp
#define ca_vocabulary_impl_select_nth_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/impl/heap_sort.hpp"
#include "2-vocabulary/impl/insertion_sort.hpp"
#include "2-vocabulary/impl/intro_sort.hpp"
#include "2-vocabulary/impl/quick_partition.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SELECT NTH ---------------------------------------------------------

	namespace impl {

		/* @DOC Puts in data[index] the element a sort by less would, nothing greater before it and
		   nothing less after: quickselect with intro_sort's partitions, O(n) on average, O(n log n)
		   at worst. index < size. */
		template <typename T, typename F>
		constexpr auto select_nth(T* const data, const ca::usz size, const ca::usz index, F& less) noexcept -> void {

			T* first = data;
			T* last = data + size;
			T* const nth = data + index;
			ca::usz budget = ca::impl::sort_budget(size);
			bool leftmost = true;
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
					T* const pivot = ca::impl::quick_partition_equal(first, last, less);
					if (nth <= pivot)
						return;
					first = pivot + 1;
					continue;
				}
				T* const pivot = ca::impl::quick_partition(first, last, less);
				if (nth == pivot)
					return;
				if (nth < pivot)
					last = pivot;
				else {
					   first = pivot + 1;
					leftmost = false;
				}
			}
		}

	} // namespace impl

} // namespace ca

#endif // ca_vocabulary_impl_select_nth_hpp
