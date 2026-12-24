#ifndef ca_services_http_buffered_call_hpp
#define ca_services_http_buffered_call_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/numeric/min.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "3-system/error/errc.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "7-services/http/call.hpp"
#include "7-services/http/is_reply_function.hpp"
#include "7-services/http/reply.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- BUFFERED CALL --------------------------------------------------

		/* @DOC The handler (is_call_handler) for responses taken whole: it gathers the head and the body
		   into a ca::http::reply, then calls F once, with it or with why the call failed. Start one
		   with the function to call, which stays where it is until then: `client.start(endpoint,
		   request, {&f})`. F (is_reply_function) may be incomplete where the type is named. */
		template <typename F, ca::is_allocator A = ca::heap>
		class buffered_call final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::buffered_call<F, A>;


				// -- private constants --------------------------------------

				static constexpr ca::u64 TRUSTED_LENGTH = 65536U;


				// -- private types ------------------------------------------

				struct call_target final {
						using self = call_target;

						F* _function;
						ca::u64 _max_body{16777216U};
						[[no_unique_address]] A _allocator{};
				}; // struct call_target


			public:

				// -- public types -------------------------------------------

				/* @DOC The function, the largest body to hold (16 MiB; errc::no_space past it), and where
				   the reply is kept. */
				using context_type = call_target;


			private:

				// -- private members ----------------------------------------

				F* _function;
				ca::u64 _left;
				ca::http::reply<A> _reply;


			public:

				// -- public lifecycle ---------------------------------------

				explicit buffered_call(const context_type& context) noexcept
				: _function{context._function}, _left{context._max_body}, _reply{context._allocator} {
					static_assert(ca::http::is_reply_function<F, A>, "a buffered_call's function takes a result<reply<A>>&");
				}


				// -- callbacks ----------------------------------------------

				/* @DOC Makes room for the length announced, up to 64 KiB: past that, only for bytes that
				   came. */
				[[nodiscard]] auto on_response(ca::http::call& c) noexcept -> ca::result<void> {

					const auto copied = _reply.set_head(c.response());
					if (!copied) [[unlikely]]
						return copied;
					return _reply.reserve_body(static_cast<ca::usz>(ca::min(ca::min(c.response().content_length().value_or(0U), _left), TRUSTED_LENGTH)));
				}

				[[nodiscard]] auto on_body(ca::http::call& c, const ca::span<const ca::byte> bytes) noexcept -> ca::result<void> {

					if (bytes.size() > _left) [[unlikely]]
						return ca::failure{ca::errc::no_space};
					const auto kept = _reply.append_body(bytes);
					if (!kept) [[unlikely]]
						return kept;
					_left -= bytes.size();
					return c.consume(bytes.size());
				}

				auto on_close(const ca::result<void>& done) noexcept -> void {

					if (!done) {
						(void)_reply.cleanup();
						ca::result<ca::http::reply<A>> outcome{ca::failure{done.error()}};
						(*_function)(outcome);
						return;
					}
					ca::result<ca::http::reply<A>> outcome{ca::move(_reply)};
					(*_function)(outcome);
					if (outcome)
						(void)outcome->cleanup();
				}

		}; // class buffered_call

	} // namespace http

} // namespace ca

#endif // ca_services_http_buffered_call_hpp
