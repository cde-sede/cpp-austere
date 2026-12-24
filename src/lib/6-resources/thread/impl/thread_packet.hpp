#ifndef ca_resources_thread_impl_thread_packet_hpp
#define ca_resources_thread_impl_thread_packet_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/latch.hpp"
#include "3-system/sync/stop_source.hpp"
#include "3-system/trace/snapshot.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- THREAD PACKET ------------------------------------------------------

	namespace impl {

		/* @DOC What a ca::thread<R> and its owner share: the outcome and, when it failed, its trace,
		   both written by the thread before _ended opens and read by the owner after; the size and
		   alignment of the whole block, a thread_task; and what asks the function to stop. */
		template <typename R>
		struct thread_packet { // final: ignore

				using self = ca::impl::thread_packet<R>;

				ca::latch _ended;
				ca::result<R> _outcome;
				ca::optional<ca::trace::snapshot> _trace;
				ca::usz _size;
				ca::usz _alignment;
				ca::stop_source _own_stop;
				ca::stop_source* _stop;

				thread_packet(const ca::usz size, const ca::usz alignment) noexcept
				: _ended{1U}, _outcome{ca::failure{ca::errc::not_recoverable}}, _trace{}, _size{size}, _alignment{alignment}, _own_stop{}, _stop{&_own_stop} {
				}

				/* @DOC Before the function starts: its token is of shared, the source of its scope,
				   asked to stop when the function fails. nullptr leaves it its own. */
				auto share_stop(ca::stop_source* const shared) noexcept -> void {
					if (shared != nullptr)
						_stop = shared;
				}

		}; // struct thread_packet

	} // namespace impl

} // namespace ca

#endif // ca_resources_thread_impl_thread_packet_hpp
