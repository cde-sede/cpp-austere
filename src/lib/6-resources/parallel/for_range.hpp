/* @DOC Performance: the functions of ca::parallel cut their indices in chunks, at most eight for each
   thread taking part, that is the pool's threads, 128 at most, and the calling one. A thread takes
   the next chunk with one atomic addition, so uneven chunks balance; the elements of a chunk go
   through a plain loop the compiler inlines the function into. The calling thread posts one
   ca::work for each other thread, from its stack (5 KiB, nothing allocated; only reduce allocates,
   for its partial results), then works too: with busy threads it does everything itself, and a
   call inside another one waits for no thread that is not already working. A sleeping thread
   takes a few microseconds to join: work shorter than that is best kept in one chunk by its
   grain. */
#ifndef ca_resources_parallel_for_range_hpp
#define ca_resources_parallel_for_range_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/traits/invoke_result.hpp"
#include "1-primitives/traits/is_invocable.hpp"
#include "1-primitives/traits/is_void.hpp"
#include "2-vocabulary/result.hpp"
#include "6-resources/parallel/impl/place.hpp"
#include "6-resources/parallel/impl/run_chunks.hpp"
#include "6-resources/thread/impl/pool_core.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PARALLEL -----------------------------------------------------------

	namespace parallel {


		// -- FOR RANGE ------------------------------------------------------

		/* @DOC body(begin, end) for consecutive parts of [first, last), each of grain indices at least
		   but the final one, on the threads of place and the calling one; returns when all have
		   ended. body is one object called by several threads at once, on parts that do not
		   overlap, and returns void or result<void>. A failure or a trap in it ends that part,
		   lets the others under way finish and begins no more: the call fails with it, with the
		   earliest part's when several failed, its trace the calling thread's. Nothing for an
		   empty range. errc::invalid_argument when place is not live. */
		template <ca::parallel::is_place P, typename F>
		requires ca::is_invocable<F&, ca::usz, ca::usz>
		[[nodiscard]] auto for_range(P& place, const ca::usz first, const ca::usz last, const ca::usz grain, F&& body) noexcept -> ca::result<void> {

			const ca::usz count = first < last ? last - first : 0U;
			auto run = [&body, first](ca::usz, const ca::usz begin, const ca::usz end) noexcept -> ca::result<void> {
				if constexpr (ca::is_void<ca::invoke_result<F&, ca::usz, ca::usz>>) {
					body(first + begin, first + end);
					return {};
				}
				else
					return body(first + begin, first + end);
			};
			ca::impl::pool_core* const core = ca::impl::place::core(place);
			return ca::impl::run_chunks(core, count, ca::impl::chunk_size(core, count, grain), ca::impl::chunk_body::of(run));
		}

		/* @DOC for_range with a grain of 1. */
		template <ca::parallel::is_place P, typename F>
		requires ca::is_invocable<F&, ca::usz, ca::usz>
		[[nodiscard]] auto for_range(P& place, const ca::usz first, const ca::usz last, F&& body) noexcept -> ca::result<void> {
			return ca::parallel::for_range(place, first, last, 1U, body);
		}

	} // namespace parallel

} // namespace ca

#endif // ca_resources_parallel_for_range_hpp
