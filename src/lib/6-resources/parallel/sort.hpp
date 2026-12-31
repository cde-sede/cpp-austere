#ifndef ca_resources_parallel_sort_hpp
#define ca_resources_parallel_sort_hpp

#include "1-primitives/bit/bit_width.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/traits/is_const.hpp"
#include "1-primitives/traits/remove_reference.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/impl/intro_sort.hpp"
#include "2-vocabulary/impl/quick_partition.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "6-resources/parallel/impl/elements.hpp"
#include "6-resources/parallel/impl/place.hpp"
#include "6-resources/parallel/impl/run_chunks.hpp"
#include "6-resources/thread/impl/pool_core.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PARALLEL -----------------------------------------------------------

	namespace impl {

		/* @DOC Ranges up to this many elements are sorted by the thread that reaches them. */
		inline constexpr ca::usz PARALLEL_SORT_GRAIN = 2048U;

		/* @DOC intro_sort_range whose two sides of a partition are sorted at once, by the threads of
		   pool, while they are longer than grain and budget partitions deep at most. Each side
		   reads the pivot before it, which nothing writes any more. */
		template <typename T, typename F>
		[[nodiscard]] auto parallel_sort_range(ca::impl::pool_core* const pool, T* first, T* const last, F& less, const ca::usz grain, ca::usz budget, const bool leftmost) noexcept -> ca::result<void> {
			while (true) {
				const ca::usz size = static_cast<ca::usz>(last - first);
				if (size <= grain || budget == 0U) {
					ca::impl::intro_sort_range(first, last, less, ca::impl::sort_budget(size), leftmost);
					return {};
				}
				--budget;
				ca::impl::place_pivot(first, last, less);
				if (!leftmost && !less(*(first - 1), *first)) {
					first = ca::impl::quick_partition_equal(first, last, less) + 1;
					continue;
				}
				T* const pivot = ca::impl::quick_partition(first, last, less);
				auto sides = [pool, first, pivot, last, &less, grain, budget, leftmost](const ca::usz side, ca::usz, ca::usz) noexcept -> ca::result<void> {
					if (side == 0U)
						return ca::impl::parallel_sort_range(pool, first, pivot, less, grain, budget, leftmost);
					return ca::impl::parallel_sort_range(pool, pivot + 1, last, less, grain, budget, false);
				};
				return ca::impl::run_chunks(pool, 2U, 1U, ca::impl::chunk_body::of(sides));
			}
		}

	} // namespace impl


	namespace parallel {


		// -- SORT -----------------------------------------------------------

		/* @DOC Sorts the elements of range in place, ascending by < or by less(a, b), a strict weak
		   order, on the threads of place and the calling one: the sort method of the sequences
		   (not stable, no allocation), the two sides of each partition sorted at once while
		   they are longer than a few thousand elements. less is called by several threads at
		   once. The first partition is one thread's, so the gain levels off at a few times its
		   speed; short ranges stay in the calling thread. A trap in less fails the call as in
		   for_range, the elements all there, in an order between the two.
		   errc::invalid_argument when place is not live. */
		template <ca::parallel::is_place P, typename R, typename F>
		requires ca::impl::has_elements<ca::remove_reference<R>> && (!ca::is_const<ca::remove_reference<ca::impl::element_reference<ca::remove_reference<R>>>>)
		[[nodiscard]] auto sort(P& place, R&& range, F&& less) noexcept -> ca::result<void> {

			ca::impl::pool_core* const core = ca::impl::place::core(place);
			if (core == nullptr) [[unlikely]]
				return ca::failure{ca::errc::invalid_argument};
			const auto elements = ca::impl::elements(range);
			const ca::usz grain = ca::impl::chunk_size(core, elements.size(), ca::impl::PARALLEL_SORT_GRAIN);
			const ca::usz budget = 2U * static_cast<ca::usz>(ca::bit_width(elements.size() / grain));
			auto whole = [core, elements, &less, grain, budget](ca::usz, ca::usz, ca::usz) noexcept -> ca::result<void> {
				return ca::impl::parallel_sort_range(core, elements.data(), elements.data() + elements.size(), less, grain, budget, true);
			};
			return ca::impl::run_chunks(core, 1U, 1U, ca::impl::chunk_body::of(whole));
		}

		template <ca::parallel::is_place P, typename R>
		requires ca::impl::has_elements<ca::remove_reference<R>> && (!ca::is_const<ca::remove_reference<ca::impl::element_reference<ca::remove_reference<R>>>>)
		[[nodiscard]] auto sort(P& place, R&& range) noexcept -> ca::result<void> {

			using element = ca::remove_reference<ca::impl::element_reference<ca::remove_reference<R>>>;

			return ca::parallel::sort(place, range, [](const element& left, const element& right) noexcept -> bool { return left < right; });
		}

	} // namespace parallel

} // namespace ca

#endif // ca_resources_parallel_sort_hpp
