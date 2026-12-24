#ifndef ca_resources_parallel_impl_place_hpp
#define ca_resources_parallel_impl_place_hpp

#include "2-vocabulary/result.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "6-resources/thread/impl/pool_core.hpp"
#include "6-resources/thread/inlined.hpp"
#include "6-resources/thread/thread_pool.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PLACE --------------------------------------------------------------

	namespace impl {

		/* @DOC What ca::parallel needs of where it runs: a pool_core, and the allocator of what it
		   keeps meanwhile. */
		struct place final {

				using self = ca::impl::place;

				template <ca::is_allocator A>
				[[nodiscard]] static auto core(const ca::thread_pool<A>& pool) noexcept -> ca::impl::pool_core* {
					return ca::impl::pool_access::core(pool);
				}

				[[nodiscard]] static auto core(const ca::threads::inlined_t&) noexcept -> ca::impl::pool_core* {
					return &ca::impl::pool_core::here();
				}

				template <ca::is_allocator A>
				[[nodiscard]] static auto allocator(const ca::thread_pool<A>& pool) noexcept -> A {
					return ca::impl::pool_access::allocator(pool);
				}

				[[nodiscard]] static auto allocator(const ca::threads::inlined_t&) noexcept -> ca::heap {
					return ca::heap{};
				}

		}; // struct place

	} // namespace impl


	/* @DOC Working on one computation with several threads. */
	namespace parallel {


		// -- IS PLACE -------------------------------------------------------

		/* @DOC Where ca::parallel runs: a ca::thread_pool, or ca::threads::inlined, the calling
		   thread alone. */
		template <typename P>
		concept is_place = requires (P& place) {
			ca::impl::place::core(place);
		};

	} // namespace parallel

} // namespace ca

#endif // ca_resources_parallel_impl_place_hpp
