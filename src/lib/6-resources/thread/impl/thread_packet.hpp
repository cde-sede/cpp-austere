#ifndef ca_resources_thread_impl_thread_packet_hpp
#define ca_resources_thread_impl_thread_packet_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/latch.hpp"
#include "3-system/trace/snapshot.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- THREAD PACKET ------------------------------------------------------

	namespace impl {

		/* @DOC What a ca::thread<R> and its owner share: the outcome and, when it failed, its trace,
		   both written by the thread before _ended opens and read by the owner after; and the size
		   and alignment of the whole block, a thread_task. */
		template <typename R>
		struct thread_packet { // final: ignore

				using self = ca::impl::thread_packet<R>;

				ca::latch _ended;
				ca::result<R> _outcome;
				ca::trace::snapshot _trace;
				ca::usz _size;
				ca::usz _alignment;

				thread_packet(const ca::usz size, const ca::usz alignment) noexcept
				: _ended{1U}, _outcome{ca::failure{ca::errc::not_recoverable}}, _trace{}, _size{size}, _alignment{alignment} {
				}

		}; // struct thread_packet

	} // namespace impl

} // namespace ca

#endif // ca_resources_thread_impl_thread_packet_hpp
