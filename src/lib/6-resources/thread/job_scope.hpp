#ifndef ca_resources_thread_job_scope_hpp
#define ca_resources_thread_job_scope_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/traits/decay.hpp"
#include "1-primitives/traits/is_void.hpp"
#include "1-primitives/utility/exchange.hpp"
#include "1-primitives/utility/forward.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/sync/stop_source.hpp"
#include "3-system/sync/stop_token.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "6-resources/thread/impl/is_task.hpp"
#include "6-resources/thread/impl/job_packet.hpp"
#include "6-resources/thread/impl/pool_core.hpp"
#include "6-resources/thread/impl/thread_task.hpp"
#include "6-resources/thread/job.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	namespace impl {

		struct scope_access;

	} // namespace impl


	// -- JOB SCOPE ----------------------------------------------------------

	/* @DOC A group of jobs of one ca::thread_pool joined together, as ca::thread_scope is of threads:
	   what pool.scope(body) hands to body. Functions taking a ca::stop_token share one:
	   request_stop() sets it, and so does the first failure. One thread at a time uses it.
	   Neither copyable nor movable. */
	template <ca::is_allocator A = ca::heap>
	class job_scope final {


		private:

			// -- friends ----------------------------------------------------

			friend struct ca::impl::scope_access;


			// -- private types ----------------------------------------------

			using self   = ca::job_scope<A>;
			using packet = ca::impl::job_packet<void>;


		public:

			// -- public types -----------------------------------------------

			using allocator_type = A;


		private:

			// -- private members --------------------------------------------

			ca::impl::pool_core* _pool;
			packet* _first;
			packet* _last;
			ca::usz _size;
			ca::stop_source _stop;
			[[no_unique_address]] A _allocator;


			// -- private lifecycle ------------------------------------------

			job_scope(ca::impl::pool_core* const pool, const A& allocator) noexcept
			: _pool{pool}, _first{nullptr}, _last{nullptr}, _size{0U}, _stop{}, _allocator{allocator} {
			}


		public:

			// -- public lifecycle -------------------------------------------

			job_scope(const self&) = delete;


			// -- assignment operators ---------------------------------------

			auto operator=(const self&) -> self& = delete;


			// -- accessors --------------------------------------------------

			/* @DOC Jobs started and not joined. */
			[[nodiscard]] auto size(void) const noexcept -> ca::usz {
				return _size;
			}


			/* @DOC The token its functions get. */
			[[nodiscard]] auto stop_token(void) const noexcept -> ca::stop_token {
				return _stop.token();
			}


			// -- methods ----------------------------------------------------

			/* @DOC Asks the functions taking a ca::stop_token, those started later included, to end
			   early. Whether nothing had yet. */
			auto request_stop(void) noexcept -> bool {
				return _stop.request_stop();
			}

			/* @DOC Gives function(), returning void or result<void>, to the pool; see
			   ca::thread_pool::start. On failure the scope is as before. */
			template <typename F>
			requires ca::impl::is_task<ca::decay<F>>
			[[nodiscard]] auto start(F&& function) noexcept -> ca::result<void> {

				static_assert(ca::is_void<ca::impl::thread_value<ca::decay<F>>>, "ca::job_scope: the function returns void or result<void>; store values through what it captures");
				auto started = ca::impl::job_access::start(_pool, _allocator, ca::forward<F>(function), &_stop);
				if (!started) [[unlikely]]
					return started.propagate();
				packet* const added = ca::impl::job_access::release(*started);
				(_last == nullptr ? _first : _last->_sibling) = added;
				_last = added;
				++_size;
				return {};
			}

			/* @DOC Waits for every job, even after one failed; fails with the error of the first
			   started that failed, its trace now the calling thread's; with errc::canceled, what a
			   function asked to stop returns, only when none failed otherwise. Empty after, no stop
			   requested, ready for more jobs. */
			[[nodiscard]] auto join(void) noexcept -> ca::result<void> {
				return this->_join(true);
			}


		private:

			// -- private methods --------------------------------------------

			[[nodiscard]] auto _join(const bool traced) noexcept -> ca::result<void> {

				ca::error first{};
				packet* next = ca::exchange(_first, nullptr);
				_last = nullptr;
				_size = 0U;
				while (next != nullptr) {
					packet* const joining = next;
					next = joining->_sibling;
					const bool replaced = first.ok() || first == ca::errc::canceled;
					const auto joined = ca::impl::job_access::join(_pool, joining, _allocator, traced && replaced);
					if (!joined && replaced)
						first = joined.error();
				}
				_stop.reset();
				if (!first.ok())
					return ca::failure{first};
				return {};
			}

	}; // class job_scope

} // namespace ca

#endif // ca_resources_thread_job_scope_hpp
