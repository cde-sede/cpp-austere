#ifndef ca_lifecycle_sync_is_lockable_hpp
#define ca_lifecycle_sync_is_lockable_hpp

#include "1-primitives/traits/is_same.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IS LOCKABLE --------------------------------------------------------

	/* @DOC What ca::locked takes: lock() and unlock(), neither failing (ca::mutex). */
	template <typename M>
	concept is_lockable = requires (M& m) {
		{ m.lock() } -> ca::is_same<void>;
		{ m.unlock() } -> ca::is_same<void>;
	};

} // namespace ca

#endif // ca_lifecycle_sync_is_lockable_hpp
