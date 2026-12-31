#ifndef ca_vocabulary_impl_heap_sort_hpp
#define ca_vocabulary_impl_heap_sort_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/move.hpp"
#include "1-primitives/utility/swap.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HEAP SORT ----------------------------------------------------------

	namespace impl {

		/* @DOC In a binary max-heap of size elements by less, all in place but data[root], which
		   may be too small: moves it down until neither child is greater. */
		template <typename T, typename F>
		constexpr auto sift_down(T* const data, ca::usz root, const ca::usz size, F& less) noexcept -> void {

			ca::usz child = 2U * root + 1U;
			if (child >= size)
				return;
			if (child + 1U < size && less(data[child], data[child + 1U]))
				++child;
			if (!less(data[root], data[child]))
				return;
			T moved = ca::move(data[root]);
			do {
				data[root] = ca::move(data[child]);
				      root = child;
				     child = 2U * root + 1U;
				if (child >= size)
					break;
				if (child + 1U < size && less(data[child], data[child + 1U]))
					++child;
			} while (less(moved, data[child]));
			data[root] = ca::move(moved);
		}

		/* @DOC In a binary max-heap by less, all in place but data[at], which may be too great:
		   moves it up until its parent is not less. */
		template <typename T, typename F>
		constexpr auto sift_up(T* const data, ca::usz at, F& less) noexcept -> void {

			if (at == 0U || !less(data[(at - 1U) / 2U], data[at]))
				return;
			T moved = ca::move(data[at]);
			do {
				const ca::usz parent = (at - 1U) / 2U;
				data[at] = ca::move(data[parent]);
				      at = parent;
			} while (at != 0U && less(data[(at - 1U) / 2U], moved));
			data[at] = ca::move(moved);
		}

		/* @DOC Makes data[0, size) a binary max-heap by less, in O(size). */
		template <typename T, typename F>
		constexpr auto make_heap(T* const data, const ca::usz size, F& less) noexcept -> void {
			for (ca::usz root = size / 2U; root != 0U; --root)
				ca::impl::sift_down(data, root - 1U, size, less);
		}

		/* @DOC Sorts data[0, size) by less in O(n log n) whatever the input, in place, not stable:
		   what intro_sort falls back on when its partitions go wrong. */
		template <typename T, typename F>
		constexpr auto heap_sort(T* const data, const ca::usz size, F& less) noexcept -> void {

			ca::impl::make_heap(data, size, less);
			for (ca::usz end = size; end > 1U; --end) {
				ca::swap(data[0], data[end - 1U]);
				ca::impl::sift_down(data, 0U, end - 1U, less);
			}
		}

	} // namespace impl

} // namespace ca

#endif // ca_vocabulary_impl_heap_sort_hpp
