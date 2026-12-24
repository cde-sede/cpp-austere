#ifndef ca_resources_parallel_impl_run_chunks_hpp
#define ca_resources_parallel_impl_run_chunks_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "6-resources/thread/impl/pool_core.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- RUN CHUNKS ---------------------------------------------------------

	namespace impl {

		/* @DOC What run_chunks calls for each chunk: run(context, chunk, first, last), from several
		   threads at once. */
		struct chunk_body final {

				using self     = ca::impl::chunk_body;
				using run_type = auto (*)(void* context, ca::usz chunk, ca::usz first, ca::usz last) noexcept -> ca::result<void>;

				run_type _run;
				void* _context;

				/* @DOC body(chunk, first, last), returning result<void>; body outlives this. */
				template <typename F>
				[[nodiscard]] static auto of(F& body) noexcept -> self {
					return self{
						[](void* const context, const ca::usz chunk, const ca::usz first, const ca::usz last) noexcept -> ca::result<void> {
							return (*static_cast<F*>(context))(chunk, first, last);
						},
						&body};
				}

		}; // struct chunk_body

		/* @DOC The size of the chunks count indices are cut in for the threads of pool and the calling
		   one: grain at least, 1 for 0, and eight chunks for each of them at most. */
		[[nodiscard]] auto chunk_size(const ca::impl::pool_core* pool, ca::usz count, ca::usz grain) noexcept -> ca::usz;

		/* @DOC How many chunks of size indices count gives, the last maybe shorter. */
		[[nodiscard]] constexpr auto chunk_count(const ca::usz count, const ca::usz size) noexcept -> ca::usz {
			return count / size + (count % size == 0U ? 0U : 1U);
		}

		/* @DOC Calls body for every chunk of [0, count), size indices each, the last maybe shorter, in
		   the calling thread and the free ones of pool, each taking the next chunk until none is
		   left. Returns when every call has. Each thread is a context: a failure or a trap ends
		   the chunk, no other begins, and that of the lowest chunk is the result, its trace the
		   calling thread's. Allocates nothing. errc::invalid_argument when pool is nullptr. */
		[[nodiscard]] auto run_chunks(ca::impl::pool_core* pool, ca::usz count, ca::usz size, ca::impl::chunk_body body) noexcept -> ca::result<void>;

	} // namespace impl

} // namespace ca

#endif // ca_resources_parallel_impl_run_chunks_hpp
