#ifndef ca_system_trace_snapshot_hpp
#define ca_system_trace_snapshot_hpp

#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/error.hpp"
#include "3-system/trace/backtrace.hpp"
#include "3-system/trace/frame.hpp"
#include "3-system/trace/record.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TRACE --------------------------------------------------------------

	namespace trace {


		// -- SNAPSHOT -------------------------------------------------------

		/* @DOC An error with a copy of its trace, in place (about 1.6 KiB, nothing allocated), good in
		   any thread and after the one it came from ended: take it with of() where the error is,
		   hand it over, and trace::import(snapshot.record()) in the thread that goes on with the
		   error. ca::report (layer 5) is the owned, formatted alternative. */
		class snapshot final {


			private:

				// -- private types ------------------------------------------

				using self = ca::trace::snapshot;


				// -- private constants --------------------------------------

				static constexpr ca::usz CAPACITY = 32U;


				// -- private members ----------------------------------------

				ca::error _error;
				ca::usz _size;
				ca::usz _dropped;
				ca::trace::frame _frames[CAPACITY];
				ca::trace::backtrace _backtrace;


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC No error, no frame. */
				constexpr snapshot(void) noexcept
				: _error{}, _size{0U}, _dropped{0U}, _frames{}, _backtrace{} {
				}

				constexpr explicit snapshot(const ca::trace::record& record) noexcept
				: _error{record.error()}, _size{ca::min(record.frames().size(), CAPACITY)}, _dropped{record.dropped()}, _frames{}, _backtrace{record.backtrace()} {
					for (ca::usz i = 0U; i < _size; ++i)
						_frames[i] = record.frames()[i];
				}

				/* @DOC error and its trace, when it is the calling thread's current one
				   (trace::of). */
				[[nodiscard]] static auto of(ca::error error) noexcept -> self;


				// -- accessors ----------------------------------------------

				[[nodiscard]] constexpr auto error(void) const noexcept -> ca::error {
					return _error;
				}

				/* @DOC The trace, borrowed from this snapshot. */
				[[nodiscard]] constexpr auto record(void) const noexcept -> ca::trace::record {
					return ca::trace::record{_error, ca::borrowed_slice<const ca::trace::frame>{_frames, _size}, _dropped, &_backtrace};
				}

		}; // class snapshot

	} // namespace trace

} // namespace ca

#endif // ca_system_trace_snapshot_hpp
