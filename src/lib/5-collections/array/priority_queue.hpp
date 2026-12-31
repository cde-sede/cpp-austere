/* @DOC Performance of ca::priority_queue<T, A, L>.

   Layout: a dynamic_array (three pointers, 24 bytes on 64-bit, plus the allocator) holding a
   binary heap: the children of the element at i are at 2i + 1 and 2i + 2, and no element is
   less than a child of its. The order L adds nothing when it is empty, as the default and
   every lambda without captures are. An empty queue owns no memory.

   | Operation | Time | Notes |
   |---|---|---|
   | top, size, empty, items | O(1) | the greatest element is the first of the block |
   | push, emplace | O(log n), O(1) on average | amortized: the array doubles; a random element climbs under two levels |
   | pop | O(log n) | the last element sinks from the top, two comparisons a level |
   | replace_top | O(log n) | one sink: a pop and a push in the time of a pop |
   | extend(view) | O(m log n), O(n + m) | whichever is less: sifted one by one, or the heap rebuilt |
   | from(array), into_array | O(n), O(1) | the array's block is taken, and given back, as it is |
   | into_sorted | O(n log n) | the second half of a heap sort, in place |
   | clone | O(n) | one allocation |
   | clear, cleanup | O(n) | O(1) for trivially destructible T |

   Space and growth: those of dynamic_array, nothing else: no node, no pointer per element.

   Locality: a sift touches one element per level, the first few levels within one cache line,
   the deep ones a line each: about log2(n) - 3 misses for a pop once the heap outgrows the
   cache, which is what a wider heap would shave and what a sorted array pays on insertion
   instead.

   Moves: an element is lifted out once, the others shift into the hole and it lands at the
   end: one move a level instead of the three of a swap.

   Copy and move: as dynamic_array. Copying is deleted, clone() is the fallible copy.
   TRIVIALLY_RELOCATABLE when A and L are.

   Inlining: everything is inline; the sifts are ca::impl::sift_up and sift_down, shared with
   the heap sort the sequences fall back on. */

#ifndef ca_collections_array_priority_queue_hpp
#define ca_collections_array_priority_queue_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/is_trivially_relocatable.hpp"
#include "1-primitives/traits/is_constructible.hpp"
#include "1-primitives/traits/is_copy_constructible.hpp"
#include "1-primitives/traits/is_default_constructible.hpp"
#include "1-primitives/traits/is_move_assignable.hpp"
#include "1-primitives/traits/is_move_constructible.hpp"
#include "1-primitives/utility/forward.hpp"
#include "1-primitives/utility/move.hpp"
#include "1-primitives/utility/swap.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/impl/heap_sort.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "4-lifecycle/is_clonable.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_stateless_allocator.hpp"
#include "5-collections/array/dynamic_array.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PRIORITY QUEUE -----------------------------------------------------

	namespace impl {

		/* @DOC The order of <: what a priority_queue compares with when given no other. */
		struct natural_order final {

				using self = ca::impl::natural_order;

				template <typename T>
				[[nodiscard]] constexpr auto operator()(const T& left, const T& right) const noexcept -> bool {
					return left < right;
				}

		}; // struct natural_order

	} // namespace impl


	/* @DOC Elements kept so that the greatest is always at hand: push in any order, top() looks
	   at the greatest and pop() takes it, each in O(log n) at most (std::priority_queue, Rust's
	   BinaryHeap, Python's heapq turned around). A binary heap in a dynamic_array from A.
	   Greatest by L, less(a, b), a strict weak order, < by default; for the smallest first, give
	   the opposite one: `ca::priority_queue<int, ca::heap, decltype([](int a, int b) { return a
	   > b; })>`. Among equivalent elements, which comes first is unspecified. items() is every
	   element, in no useful order. push and what grows can fail; pop and top answer with an
	   optional. Clean up with cleanup(). */
	template <typename T, ca::is_allocator A = ca::heap, typename L = ca::impl::natural_order>
	class priority_queue final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::priority_queue<T, A, L>;


		public:

			// -- public types -----------------------------------------------

			using value_type      = T;
			using allocator_type  = A;
			using order_type      = L;
			using size_type       = ca::usz;
			using const_reference = const T&;
			using const_iterator  = const T*;


			// -- public constants -------------------------------------------

			/* @DOC A dynamic_array and the order: containers move a priority_queue with memcpy when
			   A and L allow it. */
			static constexpr bool TRIVIALLY_RELOCATABLE = ca::is_trivially_relocatable<A> && ca::is_trivially_relocatable<L>;


		private:

			// -- private members --------------------------------------------

			ca::dynamic_array<T, A> _items;
			[[no_unique_address]] L _less;


		public:

			// -- public lifecycle -------------------------------------------

			constexpr priority_queue(void) noexcept requires ca::is_stateless_allocator<A> && ca::is_default_constructible<L>
			: _items{}, _less{} {
			}

			/* @DOC Empty, drawing memory from allocator, ordered by less. */
			constexpr explicit priority_queue(const A& allocator) noexcept requires ca::is_default_constructible<L>
			: _items{allocator}, _less{} {
			}

			constexpr priority_queue(const A& allocator, const L& less) noexcept
			: _items{allocator}, _less{less} {
			}

			priority_queue(const self&) = delete;

			constexpr priority_queue(self&& other) noexcept
			: _items{ca::move(other._items)}, _less{ca::move(other._less)} {
			}

			/* @DOC The elements of items, its block taken as it is and put in heap order: O(n),
			   where pushing them one by one is O(n log n). Nothing is allocated. */
			[[nodiscard]] static auto from(ca::dynamic_array<T, A>&& items, const L& less) noexcept -> self {

				self queue{ca::move(items), less};
				ca::impl::make_heap(queue._items.data(), queue._items.size(), queue._less);
				return queue;
			}

			[[nodiscard]] static auto from(ca::dynamic_array<T, A>&& items) noexcept -> self requires ca::is_default_constructible<L> {
				return self::from(ca::move(items), L{});
			}


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;

			/* @DOC Takes other's elements, allocator and order; the previous elements are destroyed
			   and freed. Traps when T is cleanable and elements remain: clear() or cleanup() first. */
			auto operator=(self&& other) noexcept -> self& requires ca::is_move_assignable<L> {

				if (this == &other)
					return *this;
				_items = ca::move(other._items);
				 _less = ca::move(other._less);
				return *this;
			}


			// -- iterators --------------------------------------------------

			/* @DOC Every element, the greatest first and the others in no useful order. */
			[[nodiscard]] constexpr auto begin(void) const noexcept -> const T* {
				return _items.begin();
			}

			[[nodiscard]] constexpr auto end(void) const noexcept -> const T* {
				return _items.end();
			}


			// -- accessors --------------------------------------------------

			[[nodiscard]] constexpr auto size(void) const noexcept -> ca::usz {
				return _items.size();
			}

			[[nodiscard]] constexpr auto capacity(void) const noexcept -> ca::usz {
				return _items.capacity();
			}

			[[nodiscard]] constexpr auto empty(void) const noexcept -> bool {
				return _items.empty();
			}

			[[nodiscard]] constexpr auto allocator(void) const noexcept -> const A& {
				return _items.allocator();
			}

			/* @DOC The order the queue was made with. */
			[[nodiscard]] constexpr auto order(void) const noexcept -> const L& {
				return _less;
			}

			/* @DOC The elements as they lie in the heap: the greatest first, each one not less than
			   those at twice its index plus one and plus two. */
			[[nodiscard]] constexpr auto items(void) const noexcept -> ca::borrowed_slice<const T> {
				return _items.view();
			}


			// -- element access ---------------------------------------------

			/* @DOC The greatest element, left in place, or nothing when empty. */
			[[nodiscard]] constexpr auto top(void) const noexcept -> ca::optional<const T&> {
				return _items.get(0U);
			}


			// -- modifiers --------------------------------------------------

			/* @DOC Makes room for count elements in total; never shrinks. On failure nothing changes. */
			[[nodiscard]] auto reserve(const ca::usz count) noexcept -> ca::result<void> requires ca::is_move_constructible<T> {
				return _items.reserve(count);
			}

			/* @DOC Brings capacity down to size(). On failure nothing changes. */
			[[nodiscard]] auto shrink(void) noexcept -> ca::result<void> requires ca::is_move_constructible<T> {
				return _items.shrink();
			}

			/* @DOC Adds a T built from args, growing when full. On failure nothing changes. */
			template <typename... Args>
			requires ca::is_constructible<T, Args...> && ca::is_move_constructible<T>
			[[nodiscard]] auto emplace(Args&&... args) noexcept -> ca::result<void> {

				auto added = _items.emplace(ca::forward<Args>(args)...);
				if (!added) [[unlikely]]
					return added;
				ca::impl::sift_up(_items.data(), _items.size() - 1U, _less);
				return added;
			}

			/* @DOC emplace(value). */
			[[nodiscard]] auto push(const T& value) noexcept -> ca::result<void> requires ca::is_copy_constructible<T> && ca::is_move_constructible<T> {
				return this->emplace(value);
			}

			[[nodiscard]] auto push(T&& value) noexcept -> ca::result<void> requires ca::is_move_constructible<T> {
				return this->emplace(ca::move(value));
			}

			/* @DOC Adds a copy of each element of view, which must not be of this queue. On failure
			   nothing changes. */
			[[nodiscard]] auto extend(const ca::borrowed_slice<const T> view) noexcept -> ca::result<void> requires ca::is_copy_constructible<T> && ca::is_move_constructible<T> {

				const ca::usz before = _items.size();
				auto added = _items.extend(view);
				if (!added) [[unlikely]]
					return added;
				if (view.size() >= before)
					ca::impl::make_heap(_items.data(), _items.size(), _less);
				else {
					for (ca::usz at = before; at < _items.size(); ++at)
						ca::impl::sift_up(_items.data(), at, _less);
				}
				return added;
			}

			/* @DOC Removes and returns the greatest element, or nothing when empty. */
			[[nodiscard]] auto pop(void) noexcept -> ca::optional<T> requires ca::is_move_constructible<T> {

				const ca::usz size = _items.size();
				if (size > 1U)
					ca::swap(_items.data()[0], _items.data()[size - 1U]);
				ca::optional<T> taken = _items.pop();
				if (size > 2U)
					ca::impl::sift_down(_items.data(), 0U, size - 1U, _less);
				return taken;
			}

			/* @DOC Puts value in the queue and returns the greatest element it then holds, value
			   itself when nothing in the queue is greater: a push then a pop, in one sift and
			   without growing. With the opposite order and a queue of k elements, what keeps the k
			   greatest of a stream. */
			[[nodiscard]] auto replace_top(T value) noexcept -> T requires ca::is_move_constructible<T> {

				if (_items.empty() || !_less(value, _items.data()[0]))
					return value;
				ca::swap(value, _items.data()[0]);
				ca::impl::sift_down(_items.data(), 0U, _items.size(), _less);
				return value;
			}

			/* @DOC Cleans up and destroys every element; keeps the capacity. Returns the first cleanup
			   failure, having gone through all of them. */
			[[nodiscard]] auto clear(void) noexcept -> ca::result<void> {
				return _items.clear();
			}

			/* @DOC Cleans up every element, then frees the storage: empty, usable again. */
			[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {
				return _items.cleanup();
			}

			/* @DOC The elements in heap order, block and allocator handed over as they are; the queue
			   is left empty. */
			[[nodiscard]] auto into_array(void) && noexcept -> ca::dynamic_array<T, A> {
				return ca::move(_items);
			}

			/* @DOC The elements in ascending order, sorted in their block: the queue is left empty. */
			[[nodiscard]] auto into_sorted(void) && noexcept -> ca::dynamic_array<T, A> requires ca::is_move_constructible<T> {

				for (ca::usz end = _items.size(); end > 1U; --end) {
					ca::swap(_items.data()[0], _items.data()[end - 1U]);
					ca::impl::sift_down(_items.data(), 0U, end - 1U, _less);
				}
				return ca::move(_items);
			}

			/* @DOC A copy in memory from the same allocator, with the same order; clone() of each
			   element when T has one. */
			[[nodiscard]] auto clone(void) const noexcept -> ca::result<self> requires (ca::is_clonable<T> || ca::is_copy_constructible<T>) && ca::is_copy_constructible<L> {

				auto items = _items.clone();
				if (!items) [[unlikely]]
					return items.propagate();
				return self{*ca::move(items), _less};
			}


		private:

			// -- private lifecycle ------------------------------------------

			constexpr priority_queue(ca::dynamic_array<T, A>&& items, const L& less) noexcept
			: _items{ca::move(items)}, _less{less} {
			}

	}; // class priority_queue

} // namespace ca

#endif // ca_collections_array_priority_queue_hpp
