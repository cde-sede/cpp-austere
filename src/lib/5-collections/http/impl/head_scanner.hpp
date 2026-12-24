#ifndef ca_collections_http_impl_head_scanner_hpp
#define ca_collections_http_impl_head_scanner_hpp

#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/find_byte.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- HEAD SCANNER -------------------------------------------------------

	/* @DOC What a head_scanner found: the head is not whole yet, it is, a line ends without CR LF or
	   holds nothing, or it is over the limit, in its first line or after it. */
	enum class head_scan : ca::u8 {
		more,
		whole,
		broken,
		first_line_too_long,
		too_long,
	};


	/* @DOC Looks for the empty line that ends an HTTP/1 head, once per byte however the bytes come:
	   it remembers where it stopped and where the current line starts. */
	struct head_scanner final {

			using self = ca::http::impl::head_scanner;

			ca::usz _scanned;
			ca::usz _line;

			/* @DOC The next head starts at at. */
			constexpr auto restart(const ca::usz at) noexcept -> void {

				_scanned = at;
				   _line = at;
			}

			/* @DOC The buffer moved down by by bytes. */
			constexpr auto shift(const ca::usz by) noexcept -> void {

				_scanned -= by;
				   _line -= by;
			}

			/* @DOC Goes on over input, whose head starts at at and which ends at end; head_end is past
			   the empty line for head_scan::whole. */
			[[nodiscard]] auto scan(const char* const input, const ca::usz at, const ca::usz end, const ca::usz max_head, ca::usz& head_end) noexcept -> ca::http::impl::head_scan {

				ca::usz scanned = _scanned;
				ca::usz line = _line;
				ca::usz whole = 0U;
				while (whole == 0U) {
					const char* const found = ca::find_byte(input + scanned, '\n', end - scanned);
					if (found == nullptr) {
						scanned = end;
						break;
					}
					const ca::usz feed = static_cast<ca::usz>(found - input);
					if (feed - at >= max_head)
						break;
					if (feed == line || input[feed - 1U] != '\r')
						return ca::http::impl::head_scan::broken;
					scanned = feed + 1U;
					if (feed - 1U == line)
						whole = scanned;
					else
						line = scanned;
				}
				_scanned = scanned;
				   _line = line;
				head_end = whole;
				if ((whole == 0U ? end : whole) - at > max_head)
					return line == at ? ca::http::impl::head_scan::first_line_too_long : ca::http::impl::head_scan::too_long;
				return whole == 0U ? ca::http::impl::head_scan::more : ca::http::impl::head_scan::whole;
			}

	}; // struct head_scanner

} // namespace ca::http::impl

#endif // ca_collections_http_impl_head_scanner_hpp
