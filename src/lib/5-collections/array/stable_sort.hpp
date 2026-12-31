#ifndef ca_collections_array_stable_sort_hpp
#define ca_collections_array_stable_sort_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/traits/is_const.hpp"
#include "1-primitives/traits/remove_reference.hpp"
#include "1-primitives/utility/declval.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/impl/insertion_sort.hpp"
#include "2-vocabulary/result.hpp"
#include "4-lifecycle/memory/allocate_n.hpp"
#include "4-lifecycle/memory/deallocate_n.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/array/impl/merge_sort.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- STABLE SORT --------------------------------------------------------

	namespace impl {

		/* @DOC R has the slice methods and hands out elements to reorder: a borrowed_slice of
		   non-const elements, or a mutable array, dynamic_array, slice, ... */
		template <typename R>
		concept is_sortable = ca::impl::has_slice_view<ca::remove_reference<R>> && requires (R& range) {
			requires !ca::is_const<typename decltype(range.view())::element_type>;
		};

		/* @DOC Element type of a sortable range. */
		template <typename R>
		using sorted_element = typename decltype(ca::declval<R&>().view())::element_type;

	} // namespace impl


	/* @DOC Sorts the elements of range in place, ascending by < or by less(a, b), a strict weak
	   order, keeping equivalent elements in the order they had: what sorting by one key after
	   another needs, and what the sort method of the sequences does not promise. Merge sort,
	   O(n log n) comparisons, nearly none on sorted input; elements are relocated, never
	   copied. Allocates room for half the elements, from ca::heap or the allocator given first,
	   and gives it back before returning: its failure is the only one, and leaves the range
	   untouched. 16 elements or fewer allocate nothing. */
	template <ca::is_allocator A, typename R, typename F>
	requires ca::impl::is_sortable<R>
	[[nodiscard]] auto stable_sort(const A& allocator, R&& range, F&& less) noexcept -> ca::result<void> {

		using element = ca::impl::sorted_element<R>;

		const ca::borrowed_slice<element> all = range.view();
		if (all.size() <= ca::impl::MERGE_RUN) {
			ca::impl::insertion_sort(all.data(), all.data() + all.size(), less);
			return {};
		}
		const auto block = ca::allocate_n<element>(allocator, all.size() / 2U);
		if (!block) [[unlikely]]
			return block.propagate();
		ca::impl::merge_sort(all.data(), all.size(), static_cast<element*>(block->data()), less);
		ca::deallocate_n<element>(allocator, *block);
		return {};
	}

	template <ca::is_allocator A, typename R>
	requires ca::impl::is_sortable<R>
	[[nodiscard]] auto stable_sort(const A& allocator, R&& range) noexcept -> ca::result<void> {

		using element = ca::impl::sorted_element<R>;

		return ca::stable_sort(allocator, range, [](const element& left, const element& right) noexcept -> bool { return left < right; });
	}

	template <typename R, typename F>
	requires ca::impl::is_sortable<R>
	[[nodiscard]] auto stable_sort(R&& range, F&& less) noexcept -> ca::result<void> {
		return ca::stable_sort(ca::heap{}, range, less);
	}

	template <typename R>
	requires ca::impl::is_sortable<R>
	[[nodiscard]] auto stable_sort(R&& range) noexcept -> ca::result<void> {
		return ca::stable_sort(ca::heap{}, range);
	}

} // namespace ca

#endif // ca_collections_array_stable_sort_hpp
