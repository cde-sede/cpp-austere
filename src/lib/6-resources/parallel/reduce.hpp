#ifndef ca_resources_parallel_reduce_hpp
#define ca_resources_parallel_reduce_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/traits/decay.hpp"
#include "1-primitives/traits/invoke_result.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/remove_reference.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "4-lifecycle/is_cleanable.hpp"
#include "4-lifecycle/memory/allocate_n.hpp"
#include "4-lifecycle/memory/deallocate_n.hpp"
#include "6-resources/parallel/impl/elements.hpp"
#include "6-resources/parallel/impl/place.hpp"
#include "6-resources/parallel/impl/run_chunks.hpp"
#include "6-resources/thread/impl/pool_core.hpp"
#include "6-resources/thread/impl/thread_task.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PARALLEL -----------------------------------------------------------

	namespace impl {

		/* @DOC total = step(total, args...), step returning T or a result<T>. */
		template <typename T, typename F, typename Arg>
		[[nodiscard]] auto accumulate(T& total, F& step, Arg&& arg) noexcept -> ca::result<void> {

			using returns = ca::invoke_result<F&, T, Arg>;
			static_assert(ca::is_same<ca::decay<typename ca::impl::thread_value_of<returns>::type>, T>, "ca::parallel::reduce: the functions return the type of identity, or a result of it");
			if constexpr (ca::impl::thread_value_of<returns>::FALLIBLE) {
				auto stepped = step(ca::move(total), static_cast<Arg&&>(arg));
				if (!stepped) [[unlikely]]
					return stepped.propagate();
				total = *ca::move(stepped);
			}
			else
				total = step(ca::move(total), static_cast<Arg&&>(arg));
			return {};
		}

	} // namespace impl


	namespace parallel {


		// -- REDUCE ---------------------------------------------------------

		/* @DOC The elements of range made one T, the type of identity: each part of range is folded,
		   total = fold(total, element) from a copy of identity, on the threads of place and the
		   calling one; then combine(total, total) joins the parts, in range's order, in the
		   calling thread. For the result not to depend on where range is cut, combine is
		   associative, not necessarily commutative, identity changes nothing, and combining folds
		   is folding: true of integer sums, nearly of float ones, whose last digits change with
		   the number of threads. fold is called by several threads at once. Both return T or
		   result<T>; failures and traps as in for_range, partial totals cleaned up then when
		   cleanable. identity itself for an empty range. Allocates one block, from place's
		   allocator, for the partial totals. */
		template <ca::parallel::is_place P, typename R, typename I, typename F, typename C>
		requires ca::impl::has_elements<ca::remove_reference<R>>
		      && ca::is_invocable<F&, ca::decay<I>, ca::impl::element_reference<ca::remove_reference<R>>>
		      && ca::is_invocable<C&, ca::decay<I>, ca::decay<I>>
		[[nodiscard]] auto reduce(P& place, R&& range, const I& identity, F&& fold, C&& combine) noexcept -> ca::result<ca::decay<I>> {

			using total     = ca::decay<I>;
			using partial   = ca::optional<total>;
			using reference = ca::impl::element_reference<ca::remove_reference<R>>;

			ca::impl::pool_core* const core = ca::impl::place::core(place);
			if (core == nullptr) [[unlikely]]
				return ca::failure{ca::errc::invalid_argument};
			const auto elements = ca::impl::elements(range);
			const ca::usz size = ca::impl::chunk_size(core, elements.size(), 1U);
			const ca::usz chunks = ca::impl::chunk_count(elements.size(), size);
			if (chunks == 0U)
				return total(identity);
			const auto allocator = ca::impl::place::allocator(place);
			const auto block = ca::allocate_n<partial>(allocator, chunks);
			if (!block) [[unlikely]]
				return block.propagate();
			partial* const partials = static_cast<partial*>(block->data());
			for (ca::usz i = 0U; i < chunks; ++i)
				ca::construct_at(partials + i);

			auto* const data = elements.data();
			auto fold_chunk = [&identity, &fold, partials, data](const ca::usz chunk, const ca::usz begin, const ca::usz end) noexcept -> ca::result<void> {
				total folded(identity);
				for (ca::usz i = begin; i < end; ++i) {
					const auto stepped = ca::impl::accumulate(folded, fold, static_cast<reference>(data[i]));
					if (!stepped) [[unlikely]]
						return stepped;
				}
				partials[chunk].emplace(ca::move(folded));
				return {};
			};
			auto combine_all = [&combine, partials, chunks](ca::usz, ca::usz, ca::usz) noexcept -> ca::result<void> {
				if (!partials[0]) [[unlikely]]
					return ca::failure{ca::errc::not_recoverable};
				total& combined = *partials[0];
				for (ca::usz i = 1U; i < chunks; ++i) {
					if (!partials[i]) [[unlikely]]
						return ca::failure{ca::errc::not_recoverable};
					const auto stepped = ca::impl::accumulate(combined, combine, *ca::move(partials[i]));
					if (!stepped) [[unlikely]]
						return stepped;
				}
				return {};
			};
			auto done = ca::impl::run_chunks(core, elements.size(), size, ca::impl::chunk_body::of(fold_chunk));
			if (done)
				done = ca::impl::run_chunks(&ca::impl::pool_core::here(), 1U, 1U, ca::impl::chunk_body::of(combine_all));

			auto finish = [partials, chunks, &allocator, &block](const ca::usz kept) noexcept -> void {
				for (ca::usz i = 0U; i < chunks; ++i) {
					if constexpr (ca::is_cleanable<total>) {
						if (i >= kept && partials[i])
							static_cast<void>(partials[i]->cleanup());
					}
					ca::destroy_at(partials + i);
				}
				ca::deallocate_n<partial>(allocator, *block);
			};
			if (!done || !partials[0]) [[unlikely]] {
				finish(0U);
				return done.propagate();
			}
			ca::result<total> reduced{*ca::move(partials[0])};
			finish(1U);
			return reduced;
		}

	} // namespace parallel

} // namespace ca

#endif // ca_resources_parallel_reduce_hpp
