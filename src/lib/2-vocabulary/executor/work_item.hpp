#ifndef ca_vocabulary_executor_work_item_hpp
#define ca_vocabulary_executor_work_item_hpp

#include "2-vocabulary/executor/work.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- WORK ITEM ----------------------------------------------------------

	/* @DOC Base of work any executor runs, Self deriving from work_item<Self>: Self's public on_run()
	   is called on a thread of the executor it was posted to. A Self with a public on_canceled()
	   has it called instead when the executor drops the work. Neither touches Self after it
	   destroyed itself. */
	template <typename Self> // final: ignore
	class work_item : public ca::work {


		private:

			// -- private types ----------------------------------------------

			using self = ca::work_item<Self>;


		public:

			// -- public lifecycle -------------------------------------------

			constexpr work_item(void) noexcept
			: ca::work{&self::_dispatch_to} {
			}

			constexpr work_item(const self&) noexcept = default;


			// -- assignment operators ---------------------------------------

			constexpr auto operator=(const self&) noexcept -> self& = default;


		private:

			// -- private methods --------------------------------------------

			static auto _dispatch_to(ca::work& item, void*, const bool canceled) noexcept -> void {

				Self& target = static_cast<Self&>(static_cast<self&>(item));
				if (!canceled)
					target.on_run();
				else if constexpr (requires { target.on_canceled(); })
					target.on_canceled();
			}

	}; // class work_item

} // namespace ca

#endif // ca_vocabulary_executor_work_item_hpp
