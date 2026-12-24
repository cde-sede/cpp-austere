#ifndef ca_resources_thread_impl_take_outcome_hpp
#define ca_resources_thread_impl_take_outcome_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/destroy_at.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/trace/import.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TAKE OUTCOME -------------------------------------------------------

	namespace impl {

		/* @DOC Frees the block of shared, a thread_packet or what derives from it, its function
		   destroyed already. */
		template <typename Packet, ca::is_allocator A>
		auto free_packet(const A& allocator, Packet* const shared) noexcept -> void {

			const ca::usz size = shared->_size;
			const ca::usz alignment = shared->_alignment;
			ca::destroy_at(shared);
			allocator.deallocate(ca::allocation{shared, size}, alignment);
		}

		/* @DOC The outcome of shared, whose thread is done with it, and frees its block. A failure's
		   trace becomes the calling thread's; traced false leaves that one alone, the error then
		   carrying none. */
		template <typename R, typename Packet, ca::is_allocator A>
		[[nodiscard]] auto take_outcome(const A& allocator, Packet* const shared, const bool traced) noexcept -> ca::result<R> {

			ca::result<R> outcome{ca::move(shared->_outcome)};
			if (!outcome) [[unlikely]] {
				if (traced && shared->_trace)
					outcome = ca::failure{ca::trace::import(shared->_trace->record())};
				else
					outcome = ca::failure{ca::error{outcome.error().code()}};
			}
			ca::impl::free_packet(allocator, shared);
			return outcome;
		}

	} // namespace impl

} // namespace ca

#endif // ca_resources_thread_impl_take_outcome_hpp
