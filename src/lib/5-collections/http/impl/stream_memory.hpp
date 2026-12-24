#ifndef ca_collections_http_impl_stream_memory_hpp
#define ca_collections_http_impl_stream_memory_hpp

#include "1-primitives/integers/usz.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- STREAM MEMORY ------------------------------------------------------

	/* @DOC Where an h2_core takes the memory of its streams, blocks aligned to _alignment, null when
	   there is none; and _extra bytes its user wants beside each stream. */
	struct stream_memory final {

			using self = ca::http::impl::stream_memory;

			void* _context;
			auto (*_allocate)(void*, ca::usz) noexcept -> void*;
			auto (*_deallocate)(void*, void*, ca::usz) noexcept -> void;
			ca::usz _extra;
			ca::usz _alignment;

	}; // struct stream_memory

} // namespace ca::http::impl

#endif // ca_collections_http_impl_stream_memory_hpp
