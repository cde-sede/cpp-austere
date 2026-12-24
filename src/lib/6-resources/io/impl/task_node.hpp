#ifndef ca_resources_io_impl_task_node_hpp
#define ca_resources_io_impl_task_node_hpp

#include "2-vocabulary/executor/work.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		class reactor;


		// -- TASK NODE ------------------------------------------------------

		namespace impl {

			/* @DOC The ca::work of a ca::io::task: work only a reactor runs, since it is given the
			   reactor. The base is protected, so no other executor accepts one. A copy is not
			   posted. */
			class task_node : protected ca::work { // final: ignore


				private:

					// -- friends --------------------------------------------

					friend class ca::io::reactor;


					// -- private types --------------------------------------

					using self = ca::io::impl::task_node;


				protected:

					// -- protected lifecycle --------------------------------

					constexpr explicit task_node(const ca::work::dispatch_type dispatch) noexcept
					: ca::work{dispatch} {
					}

					constexpr task_node(const self&) noexcept = default;


					// -- assignment operators -------------------------------

					constexpr auto operator=(const self&) noexcept -> self& = default;


				public:

					// -- accessors ------------------------------------------

					using ca::work::is_posted;

			}; // class task_node

		} // namespace impl

	} // namespace io

} // namespace ca

#endif // ca_resources_io_impl_task_node_hpp
