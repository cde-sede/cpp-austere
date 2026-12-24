#ifndef ca_primitives_coroutine_noop_coroutine_hpp
#define ca_primitives_coroutine_noop_coroutine_hpp

#include "1-primitives/coroutine/coroutine_handle.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- NOOP COROUTINE -----------------------------------------------------

	namespace impl {

		/* @DOC The start of every coroutine frame, on clang and gcc: what resume and destroy call,
		   with the frame. A null _resume is what done() looks for. */
		struct noop_frame final {

				using self = ca::impl::noop_frame;

				void (*_resume)(void*) noexcept;
				void (*_destroy)(void*) noexcept;

				static auto _nothing(void*) noexcept -> void {
				}

		}; // struct noop_frame

		inline constinit ca::impl::noop_frame noop{&ca::impl::noop_frame::_nothing, &ca::impl::noop_frame::_nothing};

	} // namespace impl


	/* @DOC The coroutine that does nothing when resumed or destroyed and is never done: what an
	   await_suspend returns to give control back to the resumer when it has no coroutine to hand
	   it to. */
	[[nodiscard]] inline auto noop_coroutine(void) noexcept -> ca::coroutine_handle<> {
		return ca::coroutine_handle<>::from_address(&ca::impl::noop);
	}

} // namespace ca

#endif // ca_primitives_coroutine_noop_coroutine_hpp
