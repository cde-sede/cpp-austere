#ifndef ca_collections_http_impl_h2_head_hpp
#define ca_collections_http_impl_h2_head_hpp

#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/http/field.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- H2 HEAD ------------------------------------------------------------

	/* @DOC What the fields of an HTTP/2 request say, as views of them; _listed fields of _bytes bytes
	   are those a request shows, cookies joined into one. */
	struct h2_head final {

			using self = ca::http::impl::h2_head;

			ca::sv::str _method{};
			ca::sv::str _target{};
			ca::sv::str _authority{};
			ca::optional<ca::u64> _length{};
			ca::usz _listed{0U};
			ca::usz _bytes{0U};
			ca::usz _cookies{0U};
			bool _expects{false};

	}; // struct h2_head

	/* @DOC What read_h2_head returns for fields that are no request. */
	inline constexpr ca::u32 MALFORMED = 1U;

	/* @DOC Reads the fields of a request (RFC 9113 8): 0 when it is taken, MALFORMED, or the status
	   that refuses it. */
	[[nodiscard]] auto read_h2_head(ca::borrowed_slice<const ca::http::field> list, ca::http::impl::h2_head& head) noexcept -> ca::u32;

	/* @DOC Whether list can be the trailers of a request. */
	[[nodiscard]] auto are_trailers(ca::borrowed_slice<const ca::http::field> list) noexcept -> bool;

	/* @DOC Copies the fields head lists to fields, their text to text; returns the end of the text. */
	[[nodiscard]] auto copy_fields(ca::borrowed_slice<const ca::http::field> list, const ca::http::impl::h2_head& head, ca::http::field* fields, char* text) noexcept -> char*;

	/* @DOC Copies text to at, which moves past it; returns the copy. */
	[[nodiscard]] auto copy_text(ca::sv::str text, char*& at) noexcept -> ca::sv::str;

} // namespace ca::http::impl

#endif // ca_collections_http_impl_h2_head_hpp
