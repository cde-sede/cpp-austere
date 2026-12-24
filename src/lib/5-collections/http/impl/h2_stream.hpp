#ifndef ca_collections_http_impl_h2_stream_hpp
#define ca_collections_http_impl_h2_stream_hpp

#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "5-collections/http/request.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- H2 STREAM ----------------------------------------------------------

	/* @DOC An exchange of an HTTP/2 connection, at the start of a block of _size bytes that also
	   holds what the user of the engine wants beside it, its fields, its text and its body.
	   - _body, _capacity, _end, _unconsumed: the body buffer, how much is written, how much of that is
	     not given back.
	   - _credit: what the peer may still send; _window: what may still be sent to it.
	   - _head: the response head, while it waits for room in the output. */
	struct h2_stream final {

			using self = ca::http::impl::h2_stream;

			ca::u32 _id{0U};
			ca::usz _size{0U};
			void* _extra{nullptr};
			ca::http::request _request{};
			char* _body{nullptr};
			ca::usz _capacity{0U};
			ca::usz _end{0U};
			ca::usz _unconsumed{0U};
			ca::i64 _credit{0};
			ca::i64 _window{0};
			ca::u64 _received{0U};
			ca::u64 _left{0U};
			char* _head{nullptr};
			ca::usz _head_size{0U};
			ca::usz _head_room{0U};
			bool _ended{false};
			bool _begun{false};
			bool _sized{false};
			bool _muted{false};
			bool _end_sent{false};
			bool _finishing{false};
			bool _done{false};
			bool _over{false};

	}; // struct h2_stream

} // namespace ca::http::impl

#endif // ca_collections_http_impl_h2_stream_hpp
