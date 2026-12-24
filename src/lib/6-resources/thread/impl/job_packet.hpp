#ifndef ca_resources_thread_impl_job_packet_hpp
#define ca_resources_thread_impl_job_packet_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/executor/work.hpp"
#include "3-system/error/errc.hpp"
#include "6-resources/thread/impl/thread_packet.hpp"
#include "6-resources/thread/impl/thread_task.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- JOB PACKET ---------------------------------------------------------

	namespace impl {

		/* @DOC What a ca::job<R> shares with the pool: the work the pool queues, and a thread's
		   packet. _sibling is the next job of its ca::job_scope. */
		template <typename R>
		struct job_packet : ca::work, ca::impl::thread_packet<R> { // final: ignore

				using self = ca::impl::job_packet<R>;

				self* _sibling;

				job_packet(const ca::usz size, const ca::usz alignment, const ca::work::dispatch_type dispatch) noexcept
				: ca::work{dispatch}, ca::impl::thread_packet<R>{size, alignment}, _sibling{nullptr} {
				}

				/* @DOC The dispatch function of a job whose block is a Task. */
				template <typename Task>
				static auto dispatch(ca::work& item, void*, const bool canceled) noexcept -> void {

					Task& task = static_cast<Task&>(item);
					if (canceled)
						task.refuse(ca::errc::canceled);
					else
						Task::run(&task);
				}

		}; // struct job_packet

		/* @DOC The block of a job running F. */
		template <typename F, typename R>
		using job_task = ca::impl::thread_task<F, R, ca::impl::job_packet<R>>;

	} // namespace impl

} // namespace ca

#endif // ca_resources_thread_impl_job_packet_hpp
