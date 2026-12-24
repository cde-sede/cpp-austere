#ifndef ca_collections_http_impl_h1_memory_hpp
#define ca_collections_http_impl_h1_memory_hpp

#include "1-primitives/integers/usz.hpp"
#include "5-collections/http/engine_limits.hpp"
#include "5-collections/http/impl/h1_client_core.hpp"
#include "5-collections/http/impl/h1_core.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- H1 MEMORY ----------------------------------------------------------

	/* @DOC Whether an engine can work within limits, and their memory be counted. */
	[[nodiscard]] auto are_usable(const ca::http::engine_limits& limits) noexcept -> bool;

	/* @DOC Bytes an h1_core or h1_client_core of limits works in, usable ones; aligned as a
	   ca::http::field. */
	[[nodiscard]] auto h1_memory(const ca::http::engine_limits& limits) noexcept -> ca::usz;

	/* @DOC An h1_core for a new connection over h1_memory(limits) bytes at memory. */
	[[nodiscard]] auto h1_core_over(void* memory, const ca::http::engine_limits& limits) noexcept -> ca::http::impl::h1_core;

	/* @DOC h1_core_over for the client side. */
	[[nodiscard]] auto h1_client_core_over(void* memory, const ca::http::engine_limits& limits) noexcept -> ca::http::impl::h1_client_core;

} // namespace ca::http::impl

#endif // ca_collections_http_impl_h1_memory_hpp
