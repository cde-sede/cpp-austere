#ifndef ca_resources_thread_is_launcher_hpp
#define ca_resources_thread_is_launcher_hpp

#include "1-primitives/traits/is_same.hpp"
#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IS LAUNCHER --------------------------------------------------------

	namespace impl {

		/* @DOC What the scope of a launcher hands to its body. */
		template <typename G>
		concept is_launcher_group = requires (G& group, void (&function)(void) noexcept) {
			{ group.start(function) } -> ca::is_same<ca::result<void>>;
		};

		/* @DOC A body for scope that takes any group. */
		struct launcher_body final {

				using self = ca::impl::launcher_body;

				template <ca::impl::is_launcher_group G>
				[[nodiscard]] auto operator()(G& group) const noexcept -> ca::result<void>;

		}; // struct launcher_body

	} // namespace impl


	/* @DOC Somewhere to run functions and get back what they return: start(f) gives a
	   result<owner>, whose join() is the result<R> of f; scope(body) calls body(group),
	   group.start(f) as often as it likes, and returns once all of them ended. A function
	   taking an is_launcher leaves its caller to choose: a ca::thread_pool, ca::threads::fresh
	   (a new thread each) or ca::threads::inlined (the calling thread). Take it as L&, and group
	   as auto&. */
	template <typename L>
	concept is_launcher = requires (L& launcher, void (&function)(void) noexcept, ca::impl::launcher_body body) {
		{ (*launcher.start(function)).join() } -> ca::is_same<ca::result<void>>;
		{ launcher.scope(body) } -> ca::is_same<ca::result<void>>;
	};

} // namespace ca

#endif // ca_resources_thread_is_launcher_hpp
