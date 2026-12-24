#ifndef ca_vocabulary_executor_work_hpp
#define ca_vocabulary_executor_work_hpp

#include "1-primitives/atomic/atomic.hpp"
#include "1-primitives/atomic/memory_order.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	namespace impl {

		struct work_access;

	} // namespace impl


	// -- WORK ---------------------------------------------------------------

	/* @DOC Something an executor (ca::is_executor) can run: how to run it, whether it is posted, and
	   the links of the queue it waits in, so that posting allocates nothing. Derive
	   ca::work_item<Self> to write one. It stays alive, in place, while posted. A copy is not
	   posted, and assigning one leaves both as they were.
	   mark_posted, run and cancel are for executors: mark_posted, then once, on one thread,
	   either run or cancel. */
	class work { // final: ignore


		private:

			// -- friends ----------------------------------------------------

			friend struct ca::impl::work_access;


			// -- private types ----------------------------------------------

			using self = ca::work;


		protected:

			// -- protected types --------------------------------------------

			/* @DOC Runs the work, or tells it that it was dropped when canceled. executor is what the
			   executor gave with it, nullptr from run() and cancel(). */
			using dispatch_type = void (*)(self&, void* executor, bool canceled) noexcept;


		private:

			// -- private members --------------------------------------------

			dispatch_type _dispatch;
			self* _next;
			self* _previous;
			ca::atomic<bool> _posted;


		protected:

			// -- protected lifecycle ----------------------------------------

			constexpr explicit work(const dispatch_type dispatch) noexcept
			: _dispatch{dispatch}, _next{nullptr}, _previous{nullptr}, _posted{false} {
			}

			constexpr work(const self& other) noexcept
			: self{other._dispatch} {
			}


			// -- assignment operators ---------------------------------------

			constexpr auto operator=(const self&) noexcept -> self& {
				return *this;
			}


		public:

			// -- accessors --------------------------------------------------

			/* @DOC Whether it is posted and has not started running. Any thread may ask; the answer may
			   be stale by the time it is used. */
			[[nodiscard]] auto is_posted(void) const noexcept -> bool {
				return _posted.load<ca::memory_order::acquire>();
			}


			// -- methods ----------------------------------------------------

			/* @DOC Marks it posted; false when it was already, and is then not to be queued again. */
			[[nodiscard]] auto mark_posted(void) noexcept -> bool {
				return !_posted.exchange<ca::memory_order::acq_rel>(true);
			}

			/* @DOC Runs it, no longer posted by then: it may post itself again, or be destroyed. */
			auto run(void) noexcept -> void {
				this->_leave(nullptr, false);
			}

			/* @DOC Tells it that it will not run, no longer posted by then. */
			auto cancel(void) noexcept -> void {
				this->_leave(nullptr, true);
			}


		private:

			// -- private methods --------------------------------------------

			auto _leave(void* const executor, const bool canceled) noexcept -> void {

				_posted.store<ca::memory_order::release>(false);
				_dispatch(*this, executor, canceled);
			}

	}; // class work

} // namespace ca

#endif // ca_vocabulary_executor_work_hpp
