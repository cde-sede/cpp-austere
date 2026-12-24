#ifndef ca_collections_http_impl_chunk_writer_hpp
#define ca_collections_http_impl_chunk_writer_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/sv/str.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- CHUNK WRITER -------------------------------------------------------

	/* @DOC What ends a body in chunks. */
	inline constexpr ca::sv::str FINAL_CHUNK{"0\r\n\r\n"};

	/* @DOC Room to leave for a chunk's size and line ends, of a chunk under 4 GiB. */
	inline constexpr ca::usz CHUNK_FRAME = 12U;

	/* @DOC The bytes of a body in chunks that fit in room, what ends it still to come. */
	[[nodiscard]] constexpr auto chunk_room(const ca::usz room) noexcept -> ca::usz {

		constexpr ca::usz overhead = ca::http::impl::FINAL_CHUNK.size() + ca::http::impl::CHUNK_FRAME;
		return room > overhead ? room - overhead : 0U;
	}

	/* @DOC Writes text as one chunk at to, room already made; returns the end of it. text is not
	   empty: that would end the body. */
	[[nodiscard]] inline auto write_chunk(char* const to, const ca::sv::str text) noexcept -> char* {

		char size[18];
		ca::usz first = 16U;
		size[16] = '\r';
		size[17] = '\n';
		for (ca::usz left = text.size(); left != 0U; left >>= 4U)
			size[--first] = "0123456789abcdef"[left & 0xFU];
		char* const data = to + (18U - first);
		ca::copy_bytes(to, size + first, 18U - first);
		ca::copy_bytes(data, text.data(), text.size());
		ca::copy_bytes(data + text.size(), "\r\n", 2U);
		return data + text.size() + 2U;
	}

} // namespace ca::http::impl

#endif // ca_collections_http_impl_chunk_writer_hpp
