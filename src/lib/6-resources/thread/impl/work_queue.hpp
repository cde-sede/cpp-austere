#ifndef ca_resources_thread_impl_work_queue_hpp
#define ca_resources_thread_impl_work_queue_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/executor/impl/work_access.hpp"
#include "2-vocabulary/executor/work.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- WORK QUEUE ---------------------------------------------------------

	namespace impl {

		/* @DOC Works in the order pushed, linked through themselves. Not synchronized. */
		class work_queue final {


			private:

				// -- private types ------------------------------------------

				using self   = ca::impl::work_queue;
				using access = ca::impl::work_access;


				// -- private members ----------------------------------------

				ca::work* _first;
				ca::work* _last;
				ca::usz _size;


			public:

				// -- public lifecycle ---------------------------------------

				constexpr work_queue(void) noexcept
				: _first{nullptr}, _last{nullptr}, _size{0U} {
				}

				work_queue(const self&) = delete;


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto size(void) const noexcept -> ca::usz {
					return _size;
				}


				// -- methods ------------------------------------------------

				/* @DOC item is in no queue. */
				auto push(ca::work& item) noexcept -> void {

					    access::next(item) = nullptr;
					access::previous(item) = _last;
					(_last == nullptr ? _first : access::next(*_last)) = &item;
					_last = &item;
					++_size;
				}

				[[nodiscard]] auto pop(void) noexcept -> ca::optional<ca::work&> {

					if (_first == nullptr)
						return ca::nullopt;
					ca::work& popped = *_first;
					this->_unlink(popped);
					return popped;
				}

				/* @DOC Takes item out; false when it is not in the queue. item is in this queue or in
				   none. */
				[[nodiscard]] auto remove(ca::work& item) noexcept -> bool {

					if (access::previous(item) == nullptr && _first != &item)
						return false;
					this->_unlink(item);
					return true;
				}


			private:

				// -- private methods ----------------------------------------

				auto _unlink(ca::work& item) noexcept -> void {

					ca::work* const next = access::next(item);
					ca::work* const previous = access::previous(item);
					(previous == nullptr ? _first : access::next(*previous)) = next;
					(next == nullptr ? _last : access::previous(*next)) = previous;
					    access::next(item) = nullptr;
					access::previous(item) = nullptr;
					--_size;
				}

		}; // class work_queue

	} // namespace impl

} // namespace ca

#endif // ca_resources_thread_impl_work_queue_hpp
