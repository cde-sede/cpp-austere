// The client side of an HTTP/2 connection, just able to try ca's server side, for tests and
// fuzzing: h2_writer writes frames, h2_reader checks those received and puts them in words. Header
// blocks go through ca's own hpack code, which http_hpack checks against the RFC's examples.
#ifndef ca_tests_http_h2_peer_hpp
#define ca_tests_http_h2_peer_hpp

#include "1-primitives/debug/trap.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/utility/initializer_list.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/format/format_append.hpp"
#include "5-collections/http/field.hpp"
#include "5-collections/http/impl/h2_codes.hpp"
#include "5-collections/http/impl/hpack_decoder.hpp"
#include "5-collections/http/impl/hpack_writer.hpp"
#include "5-collections/string/str.hpp"

namespace http_test {

	using ca::http::impl::h2_frame;

	inline constexpr ca::u32 END_STREAM = 1U;
	inline constexpr ca::u32 END_HEADERS = 4U;

	/* Appends to text, or traps. */
	[[gnu::noinline]] inline auto put(ca::str& text, const ca::sv::str more) noexcept -> void {
		if (!text.append(more))
			ca::trap("out of memory");
	}

	struct h2_writer final {

		ca::str text{};

		auto number(const ca::u32 value, const ca::u32 size) noexcept -> void {
			for (ca::u32 i = size; i != 0U; --i) {
				const char c = static_cast<char>(value >> 8U * (i - 1U));
				put(text, ca::sv::str{&c, 1U});
			}
		}

		auto frame(const h2_frame type, const ca::u32 flags, const ca::u32 id, const ca::sv::str content) noexcept -> h2_writer& {
			number(static_cast<ca::u32>(content.size()), 3U);
			number(static_cast<ca::u32>(type), 1U);
			number(flags, 1U);
			number(id, 4U);
			put(text, content);
			return *this;
		}

		/* The preface and an empty SETTINGS. */
		auto hello(void) noexcept -> h2_writer& {
			put(text, ca::sv::str{ca::http::impl::H2_PREFACE, ca::http::impl::H2_PREFACE_SIZE});
			return frame(h2_frame::settings, 0U, 0U, "");
		}

		auto setting(const ca::u32 name, const ca::u32 value) noexcept -> h2_writer& {
			number(6U, 3U);
			number(4U, 1U);
			number(0U, 1U);
			number(0U, 4U);
			number(name, 2U);
			number(value, 4U);
			return *this;
		}

		auto window(const ca::u32 id, const ca::u32 count) noexcept -> h2_writer& {
			number(4U, 3U);
			number(8U, 1U);
			number(0U, 1U);
			number(id, 4U);
			number(count, 4U);
			return *this;
		}

		auto reset(const ca::u32 id, const ca::u32 why) noexcept -> h2_writer& {
			number(4U, 3U);
			number(3U, 1U);
			number(0U, 1U);
			number(id, 4U);
			number(why, 4U);
			return *this;
		}

		auto fields(const ca::u32 id, const ca::u32 flags, const ca::borrowed_slice<const ca::http::field> list) noexcept -> h2_writer& {
			ca::byte block[16384];
			ca::http::impl::hpack_writer writer{block};
			for (const ca::http::field& f : list) {
				if (static_cast<ca::usz>(writer._at - block) + f.name().size() + f.value().size() + 32U > sizeof(block))
					ca::trap("a block too large");
				writer._put_number(0U, 4U, 0U);
				writer._put_string(f.name());
				writer._put_string(f.value());
			}
			return frame(h2_frame::headers, flags, id, ca::sv::str{reinterpret_cast<const char*>(block), static_cast<ca::usz>(writer._at - block)});
		}

		auto fields(const ca::u32 id, const ca::u32 flags, const ca::initializer_list<ca::http::field> list) noexcept -> h2_writer& {
			return fields(id, flags, ca::borrowed_slice<const ca::http::field>{list.begin(), list.size()});
		}

		/* A request without fields of its own. */
		auto request(const ca::u32 id, const ca::sv::str method, const ca::sv::str path, const bool ends) noexcept -> h2_writer& {
			return fields(id, ends ? END_HEADERS | END_STREAM : END_HEADERS, {{":method", method}, {":scheme", "http"}, {":path", path}, {":authority", "h"}});
		}

		auto data(const ca::u32 id, const ca::sv::str content, const bool ends) noexcept -> h2_writer& {
			return frame(h2_frame::data, ends ? END_STREAM : 0U, id, content);
		}
	};

	/* What a server sent, a few characters per frame, streams named by their id:
	   "1:200 a=b" and "1+5" for a head and 5 bytes, each with "." when it ends the stream, "1!8" for a
	   reset, "1^9" for a window, "S" and "s" for SETTINGS and its ACK, "P" for a PING's, "G0/1" for a
	   GOAWAY with its error and last stream. Fields that change (date) are left out. */
	struct h2_reader final {

		ca::http::impl::hpack_decoder decoder{};
		ca::str held{};
		ca::str said{};
		ca::usz bytes{0U};
		bool begun[256]{};
		bool ended[256]{};

		auto read(const ca::sv::str more) noexcept -> bool {
			put(held, more);
			ca::usz at = 0U;
			for (;;) {
				const ca::sv::str rest = held.view().without_prefix(at);
				if (rest.size() < 9U)
					break;
				const ca::usz size = number(rest, 0U, 3U);
				if (size > 16384U)
					return false;
				if (rest.size() < 9U + size)
					break;
				if (!take(static_cast<h2_frame>(number(rest, 3U, 1U)), number(rest, 4U, 1U), number(rest, 5U, 4U), rest.slice(9U, size)))
					return false;
				at += 9U + size;
			}
			char kept[16393];
			const ca::sv::str rest = held.view().without_prefix(at);
			for (ca::usz i = 0U; i < rest.size(); ++i)
				kept[i] = rest[i];
			const ca::usz count = rest.size();
			held.clear();
			put(held, ca::sv::str{kept, count});
			return true;
		}

		auto cleanup(void) noexcept -> bool {
			return held.cleanup() && said.cleanup();
		}

		static auto number(const ca::sv::str text, const ca::usz at, const ca::usz size) noexcept -> ca::u32 {
			ca::u32 value = 0U;
			for (ca::usz i = 0U; i < size; ++i)
				value = value << 8U | static_cast<ca::byte>(text[at + i]);
			return value;
		}

		auto take(const h2_frame type, const ca::u32 flags, const ca::u32 id, const ca::sv::str content) noexcept -> bool {
			const ca::sv::str end = (flags & END_STREAM) != 0U ? "." : "";
			const ca::u32 at = id % 256U;
			const bool ends = (flags & END_STREAM) != 0U;
			if (id < 256U && (type == h2_frame::data || type == h2_frame::headers || type == h2_frame::rst_stream)) {
				if ((ended[at] && type != h2_frame::rst_stream) || (!begun[at] && type == h2_frame::data))
					return false;
				begun[at] = begun[at] || type == h2_frame::headers;
				ended[at] = ended[at] || type == h2_frame::rst_stream || ends;
			}
			switch (type) {
			case h2_frame::data:
				bytes += content.size();
				return id != 0U && ca::format_append(said, "{}+{}{} ", id, content.size(), end);
			case h2_frame::headers: {
				ca::http::field fields[64];
				char text[16384];
				ca::http::impl::field_list list{fields, text, 64U, sizeof(text), 0U, 0U, 0U, false};
				if (id == 0U || (flags & END_HEADERS) == 0U || !decoder.decode(ca::span<const char>{content.data(), content.size()}.bytes(), list) || list._too_large || list._count == 0U || fields[0].name() != ":status")
					return false;
				bool fine = static_cast<bool>(ca::format_append(said, "{}:{}", id, fields[0].value()));
				for (ca::usz i = 1U; i < list._count; ++i)
					fine = fine && (fields[i].name() == "date" || ca::format_append(said, " {}={}", fields[i].name(), fields[i].value()));
				return fine && ca::format_append(said, "{} ", end);
			}
			case h2_frame::rst_stream:
				return id != 0U && content.size() == 4U && ca::format_append(said, "{}!{} ", id, number(content, 0U, 4U));
			case h2_frame::settings:
				return id == 0U && content.size() % 6U == 0U && ca::format_append(said, "{} ", (flags & 1U) != 0U ? ca::sv::str{"s"} : ca::sv::str{"S"});
			case h2_frame::ping:
				return id == 0U && content.size() == 8U && flags == 1U && ca::format_append(said, "P ");
			case h2_frame::goaway:
				return id == 0U && content.size() == 8U && ca::format_append(said, "G{}/{} ", number(content, 4U, 4U), number(content, 0U, 4U));
			case h2_frame::window_update:
				return content.size() == 4U && number(content, 0U, 4U) != 0U && ca::format_append(said, "{}^{} ", id, number(content, 0U, 4U));
			case h2_frame::priority:
			case h2_frame::push_promise:
			case h2_frame::continuation:
				return false;
			}
			return false;
		}
	};

} // namespace http_test

#endif // ca_tests_http_h2_peer_hpp
