#ifndef ca_services_http_impl_service_table_hpp
#define ca_services_http_impl_service_table_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "7-services/http/exchange.hpp"
#include "7-services/http/exchange_end.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {

	class server_core;


	// -- SERVICE TABLE ------------------------------------------------------

	/* @DOC What a server_core calls of the handler and allocator types of its server: one constant
	   table per server<H, A>, so everything else is compiled once. */
	struct service_table final {

			using self = ca::http::impl::service_table;

			ca::usz _handler_size;
			ca::usz _handler_alignment;
			auto (*_open)(ca::http::impl::server_core&, void*) noexcept -> void;
			auto (*_on_request)(void*, ca::http::exchange&) noexcept -> ca::result<void>;
			auto (*_on_body)(void*, ca::http::exchange&, ca::span<const ca::byte>) noexcept -> ca::result<void>;
			auto (*_on_body_end)(void*, ca::http::exchange&) noexcept -> ca::result<void>;
			auto (*_on_writable)(void*, ca::http::exchange&) noexcept -> ca::result<void>;
			auto (*_on_close)(void*, ca::http::exchange_end) noexcept -> void;
			auto (*_allocate)(const ca::http::impl::server_core&, ca::usz, ca::usz) noexcept -> ca::result<ca::allocation>;
			auto (*_deallocate)(const ca::http::impl::server_core&, ca::allocation, ca::usz) noexcept -> void;

	}; // struct service_table

} // namespace ca::http::impl

#endif // ca_services_http_impl_service_table_hpp
