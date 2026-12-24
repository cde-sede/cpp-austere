#ifndef ca_collections_http_impl_h2_codes_hpp
#define ca_collections_http_impl_h2_codes_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- H2 CODES -----------------------------------------------------------

	/* @DOC Types of HTTP/2 frames (RFC 9113 6). */
	enum class h2_frame : ca::byte {
		data          = 0U,
		headers       = 1U,
		priority      = 2U,
		rst_stream    = 3U,
		settings      = 4U,
		push_promise  = 5U,
		ping          = 6U,
		goaway        = 7U,
		window_update = 8U,
		continuation  = 9U,
	};

	/* @DOC Why a stream or a connection ends (RFC 9113 7). */
	enum class h2_error : ca::u32 {
		none              = 0U,
		protocol          = 1U,
		internal          = 2U,
		flow_control      = 3U,
		stream_closed     = 5U,
		frame_size        = 6U,
		refused_stream    = 7U,
		cancel            = 8U,
		compression       = 9U,
		enhance_your_calm = 11U,
	};

	/* @DOC The size of a frame's header. */
	inline constexpr ca::usz H2_HEADER = 9U;

	/* @DOC The largest frame content received, and sent. */
	inline constexpr ca::usz H2_MAX_FRAME = 16384U;

	/* @DOC What a client's connection starts with. */
	inline constexpr char H2_PREFACE[] = "PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n";

	/* @DOC The size of H2_PREFACE. */
	inline constexpr ca::usz H2_PREFACE_SIZE = 24U;

} // namespace ca::http::impl

#endif // ca_collections_http_impl_h2_codes_hpp
