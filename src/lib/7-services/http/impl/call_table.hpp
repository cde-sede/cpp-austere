#ifndef ca_services_http_impl_call_table_hpp
#define ca_services_http_impl_call_table_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "7-services/http/call.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {

	class client_core;


	// -- CALL TABLE ---------------------------------------------------------

	/* @DOC What an untyped client_core calls of the ca::http::client<H, A> over it: the handler's
	   size, how to build one at an address from a context, its callbacks (on_close destroys it too),
	   and the allocator. */
	struct call_table final {

			using self = ca::http::impl::call_table;

			ca::usz _handler_size;
			ca::usz _handler_alignment;
			auto (*_open)(void* at, const void* context) noexcept -> void;
			auto (*_on_response)(void* handler, ca::http::call& c) noexcept -> ca::result<void>;
			auto (*_on_body)(void* handler, ca::http::call& c, ca::span<const ca::byte> bytes) noexcept -> ca::result<void>;
			auto (*_on_body_end)(void* handler, ca::http::call& c) noexcept -> ca::result<void>;
			auto (*_on_writable)(void* handler, ca::http::call& c) noexcept -> ca::result<void>;
			auto (*_on_close)(void* handler, const ca::result<void>& done) noexcept -> void;
			auto (*_allocate)(const ca::http::impl::client_core& client, ca::usz size, ca::usz alignment) noexcept -> ca::result<ca::allocation>;
			auto (*_deallocate)(const ca::http::impl::client_core& client, ca::allocation block, ca::usz alignment) noexcept -> void;

	}; // struct call_table

} // namespace ca::http::impl

#endif // ca_services_http_impl_call_table_hpp
