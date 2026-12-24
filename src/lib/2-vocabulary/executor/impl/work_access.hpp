#ifndef ca_vocabulary_executor_impl_work_access_hpp
#define ca_vocabulary_executor_impl_work_access_hpp

#include "2-vocabulary/executor/work.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- WORK ACCESS --------------------------------------------------------

	namespace impl {

		/* @DOC The parts of a ca::work only ca's own executors touch. */
		struct work_access final {

				using self = ca::impl::work_access;

				/* @DOC The links, the executor's to use from mark_posted until the work runs. */
				[[nodiscard]] static auto next(ca::work& item) noexcept -> ca::work*& {
					return item._next;
				}

				[[nodiscard]] static auto previous(ca::work& item) noexcept -> ca::work*& {
					return item._previous;
				}

				/* @DOC No longer posted, its functions not called. */
				static auto withdraw(ca::work& item) noexcept -> void {
					item._posted.store<ca::memory_order::release>(false);
				}

				/* @DOC item.run(), executor given to it. */
				static auto run(ca::work& item, void* const executor) noexcept -> void {
					item._leave(executor, false);
				}

		}; // struct work_access

	} // namespace impl

} // namespace ca

#endif // ca_vocabulary_executor_impl_work_access_hpp
