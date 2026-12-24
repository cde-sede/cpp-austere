#ifndef ca_services_http_reply_hpp
#define ca_services_http_reply_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/fields.hpp"
#include "5-collections/http/response.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- HTTP ---------------------------------------------------------------

	namespace http {


		// -- REPLY ----------------------------------------------------------

		/* @DOC A whole response, head and body, in memory of its own: what fetch returns, and outlives
		   the connection it came by. Its views last until cleanup(), moves included. */
		template <ca::is_allocator A = ca::heap>
		class reply final {


			private:

				// -- private types ------------------------------------------

				using self = ca::http::reply<A>;


			public:

				// -- public types -------------------------------------------

				using allocator_type = A;

				/* @DOC The same reply over allocator B. */
				template <ca::is_allocator B>
				using rebind = ca::http::reply<B>;


			private:

				// -- private members ----------------------------------------

				ca::dynamic_array<char, A> _text;
				ca::dynamic_array<ca::http::field, A> _fields;
				ca::dynamic_array<char, A> _body;
				ca::u32 _status;


			public:

				// -- public lifecycle ---------------------------------------

				/* @DOC An empty one, status 0, its memory to come from allocator. */
				explicit reply(const A& allocator) noexcept
				: _text{allocator}, _fields{allocator}, _body{allocator}, _status{0U} {
				}

				reply(const self&) = delete;

				/* @DOC Takes other's memory, leaving it empty. */
				reply(self&& other) noexcept
				: _text{ca::move(other._text)}, _fields{ca::move(other._fields)}, _body{ca::move(other._body)}, _status{other._status} {
				}


				// -- assignment operators -----------------------------------

				auto operator=(const self&) -> self& = delete;

				auto operator=(self&&) -> self& = delete;


				// -- accessors ----------------------------------------------

				[[nodiscard]] auto status(void) const noexcept -> ca::u32 {
					return _status;
				}

				[[nodiscard]] auto fields(void) const noexcept -> ca::http::fields {
					return ca::http::fields{ca::borrowed_slice<const ca::http::field>{_fields.data(), _fields.size()}};
				}

				/* @DOC The value of the first field called name, in any case. */
				[[nodiscard]] auto field(const ca::sv::str name) const noexcept -> ca::optional<ca::sv::str> {
					return this->fields().get(name);
				}

				[[nodiscard]] auto body(void) const noexcept -> ca::sv::str {
					return ca::sv::str{_body.data(), _body.size()};
				}


				// -- methods ------------------------------------------------

				/* @DOC Copies the head of response, for an empty reply. */
				[[nodiscard]] auto set_head(const ca::http::response& response) noexcept -> ca::result<void> {

					ca::usz size = 0U;
					for (const ca::http::field& f : response.fields())
						size += f.name().size() + f.value().size();
					ca::result<void> done = _text.reserve(size);
					if (done)
						done = _fields.reserve(response.fields().size());
					for (const ca::http::field& f : response.fields()) {
						if (!done) [[unlikely]]
							return done;
						const ca::usz at = _text.size();
						done = _text.extend(ca::borrowed_slice<const char>{f.name().data(), f.name().size()});
						if (done)
							done = _text.extend(ca::borrowed_slice<const char>{f.value().data(), f.value().size()});
						if (done)
							done = _fields.append(ca::http::field{ca::sv::str{_text.data() + at, f.name().size()}, ca::sv::str{_text.data() + at + f.name().size(), f.value().size()}});
					}
					_status = response.status();
					return done;
				}

				/* @DOC Makes room for size bytes of body in all. */
				[[nodiscard]] auto reserve_body(const ca::usz size) noexcept -> ca::result<void> {
					return _body.reserve(size);
				}

				/* @DOC Adds a copy of bytes to the body. */
				[[nodiscard]] auto append_body(const ca::span<const ca::byte> bytes) noexcept -> ca::result<void> {
					return _body.extend(ca::borrowed_slice<const char>{reinterpret_cast<const char*>(bytes.data()), bytes.size()});
				}


				// -- cleanup ------------------------------------------------

				/* @DOC Gives the memory back; the reply is empty after. */
				[[nodiscard]] auto cleanup(void) noexcept -> ca::result<void> {

					const ca::result<void> text = _text.cleanup();
					const ca::result<void> fields = _fields.cleanup();
					const ca::result<void> body = _body.cleanup();
					_status = 0U;
					if (!text)
						return text;
					return fields ? body : fields;
				}

		}; // class reply

	} // namespace http

} // namespace ca

#endif // ca_services_http_reply_hpp
