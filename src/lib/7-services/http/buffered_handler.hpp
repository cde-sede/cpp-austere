#ifndef ca_services_http_buffered_handler_hpp
#define ca_services_http_buffered_handler_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/numeric/min.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/http/refuse.hpp"
#include "7-services/http/exchange.hpp"
#include "7-services/http/exchange_end.hpp"
#include "7-services/http/is_simple_handler.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- BUFFERED HANDLER -----------------------------------------------

		/* @DOC The handler (is_handler) behind serve and make_simple: it gathers the whole body, then
		   calls F once. An F that answers nothing is answered for with a 500. */
		template <ca::http::is_simple_handler F, ca::is_allocator A = ca::heap>
		class buffered_handler final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::buffered_handler<F, A>;

				struct call_target final {
						using self = call_target;

						F* _function;
						[[no_unique_address]] A _allocator;
				}; // struct call_target


				// -- private constants --------------------------------------

				static constexpr ca::u64 TRUSTED_LENGTH = 65536U;


			public:

				// -- public types -------------------------------------------

				/* @DOC The function, and where bodies are gathered. */
				using context_type = call_target;


			private:

				// -- private members ----------------------------------------

				F* _function;
				ca::dynamic_array<char, A> _body;


			public:

				// -- public lifecycle ---------------------------------------

				explicit buffered_handler(const context_type& context) noexcept
				: _function{context._function}, _body{context._allocator} {
				}


				// -- callbacks ----------------------------------------------

				/* @DOC Makes room for the length announced, up to 64 KiB: past that, only for bytes that
				   came. */
				[[nodiscard]] auto on_request(ca::http::exchange& x) noexcept -> ca::result<void> {
					return _body.reserve(static_cast<ca::usz>(ca::min(x.request().content_length().value_or(0U), TRUSTED_LENGTH)));
				}

				[[nodiscard]] auto on_body(ca::http::exchange& x, const ca::span<const ca::byte> bytes) noexcept -> ca::result<void> {

					const auto kept = _body.extend(ca::borrowed_slice<const char>{reinterpret_cast<const char*>(bytes.data()), bytes.size()});
					if (!kept) [[unlikely]]
						return kept.propagate();
					return x.consume(bytes.size());
				}

				[[nodiscard]] auto on_body_end(ca::http::exchange& x) noexcept -> ca::result<void> {

					const ca::result<void> done = this->_call(x);
					if (!done)
						return done;
					if (!x.is_finished())
						return ca::http::refuse(500U);
					return done;
				}

				auto on_close(const ca::http::exchange_end) noexcept -> void {
					(void)_body.cleanup();
				}


			private:

				// -- private methods ----------------------------------------

				[[nodiscard]] auto _call(ca::http::exchange& x) noexcept -> ca::result<void> {

					if constexpr (ca::http::impl::has_body_parameter<F>)
						return (*_function)(x, ca::sv::str{_body.data(), _body.size()});
					else
						return (*_function)(x);
				}

		}; // class buffered_handler

	} // namespace http

} // namespace ca

#endif // ca_services_http_buffered_handler_hpp
