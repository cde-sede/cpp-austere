#ifndef ca_vocabulary_impl_insertion_sort_hpp
#define ca_vocabulary_impl_insertion_sort_hpp

#include "1-primitives/utility/move.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- INSERTION SORT -----------------------------------------------------

	namespace impl {

		/* @DOC Sorts [first, last) by less, stable, each element moved down to its place: O(n^2)
		   moves, what the other sorts end with on short ranges. */
		template <typename T, typename F>
		constexpr auto insertion_sort(T* const first, T* const last, F& less) noexcept -> void {

			if (last - first < 2)
				return;
			for (T* at = first + 1; at != last; ++at) {
				if (!less(*at, *(at - 1)))
					continue;
				T moved = ca::move(*at);
				T* hole = at;
				do {
					*hole = ca::move(*(hole - 1));
					--hole;
				} while (hole != first && less(moved, *(hole - 1)));
				*hole = ca::move(moved);
			}
		}

	} // namespace impl

} // namespace ca

#endif // ca_vocabulary_impl_insertion_sort_hpp
