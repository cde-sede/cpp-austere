#ifndef ca_system_trace_import_hpp
#define ca_system_trace_import_hpp

#include "2-vocabulary/error.hpp"
#include "3-system/trace/record.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TRACE --------------------------------------------------------------

	namespace trace {


		// -- IMPORT ---------------------------------------------------------

		/* @DOC Makes record's trace the calling thread's, frames, dropped count and backtrace, and
		   returns its error numbered with it, to extend with trace::context or read with
		   trace::of here. Replaces the thread's trace; a record without frames leaves it alone and
		   gives an error without a trace. record must stay readable during the call: another
		   thread's own record is not (it lives in that thread), its trace::snapshot is. */
		[[nodiscard, gnu::cold]] auto import(const ca::trace::record& record) noexcept -> ca::error;

	} // namespace trace

} // namespace ca

#endif // ca_system_trace_import_hpp
