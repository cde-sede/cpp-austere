#ifndef ca_vocabulary_executor_is_executor_hpp
#define ca_vocabulary_executor_is_executor_hpp

#include "1-primitives/traits/is_same.hpp"
#include "2-vocabulary/executor/work.hpp"
#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IS EXECUTOR --------------------------------------------------------

	/* @DOC Somewhere to run work: post(item), from any thread, has item run once, later, on a thread
	   of the executor, and returns without waiting for it. Work already posted is not posted a
	   second time, and that succeeds. Allocates nothing. On which thread, in which order and
	   beside what else it runs is the executor's to say: ca::io::reactor (its own thread, in
	   order), ca::thread_pool (any of its threads, several at once). */
	template <typename E>
	concept is_executor = requires (E& executor, ca::work& item) {
		{ executor.post(item) } -> ca::is_same<ca::result<void>>;
	};

} // namespace ca

#endif // ca_vocabulary_executor_is_executor_hpp
