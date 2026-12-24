// expect: exit 0
// ca::http::h1_client_engine: the bytes of its requests; what it reports for a response's bytes, the
// same whole or split anywhere; which connections take another request; flow control; misuse; an
// exchange with ca::http::h1_engine.
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/error/error_name.hpp"
#include "5-collections/format/format_append.hpp"
#include "5-collections/http/event.hpp"
#include "5-collections/http/h1_client_engine.hpp"
#include "5-collections/http/h1_engine.hpp"
#include "5-collections/http/response_event.hpp"
#include "5-collections/string/str.hpp"

namespace {

	using engine_type = ca::http::h1_client_engine<>;
	using ca::http::response_event_kind;

	auto text_of(const ca::span<const ca::byte> bytes) noexcept -> ca::sv::str {
		return ca::sv::str{reinterpret_cast<const char*>(bytes.data()), bytes.size()};
	}

	/* Sends a request of method and feeds input to it step bytes at a time, logging the events, then
	   whether the connection takes another request. */
	auto play(const ca::sv::str method, const ca::sv::str input, const ca::usz step, const bool closes, ca::str& log) noexcept -> bool {

		auto engine = engine_type::make({.max_head = 128U, .max_fields = 4U, .max_body = 20U, .input_buffer = 64U, .output_buffer = 512U});
		if (!engine || !log.resize(0U))
			return false;
		auto stream = engine->begin(method, "/", "h", {}, 0U);
		if (!stream || !engine->finish(*stream))
			return false;
		engine->sent(engine->output().size());
		ca::sv::str left = input;
		bool ended = false;
		for (ca::u32 idle = 0U; idle < 3U;) {
			auto event = engine->next_event();
			if (!event) {
				if (!ca::format_append(log, "{};", ca::sys::error_name(event.error())))
					return false;
			}
			else if (*event) {
				const ca::http::response_event& e = **event;
				bool fine = true;
				switch (e.kind()) {
				case response_event_kind::response:
					fine = static_cast<bool>(ca::format_append(log, "{} ", e.response().status()));
					for (const ca::http::field& f : e.response().fields())
						fine = fine && ca::format_append(log, "{}={},", f.name(), f.value());
					fine = fine && log.append(":");
					break;
				case response_event_kind::body:
					fine = log.append(text_of(e.body())) && engine->consume(e.stream(), e.body().size());
					break;
				case response_event_kind::end:
					fine = static_cast<bool>(log.append(";"));
					break;
				}
				if (!fine)
					return false;
				idle = 0U;
				continue;
			}
			const ca::usz taken = engine->receive(left.prefix(step));
			left = left.without_prefix(taken);
			if (left.empty() && closes && !ended) {
				engine->receive_end();
				ended = true;
			}
			idle += taken == 0U ? 1U : 0U;
		}
		if (engine->is_ready() && !log.append("+"))
			return false;
		return static_cast<bool>(engine->cleanup());
	}

	struct dialogue final {
		ca::sv::str method;
		ca::sv::str input;
		ca::sv::str log;
		bool closes{false};
	};

	constexpr dialogue DIALOGUES[] = {
		{"GET", "HTTP/1.1 200 OK\r\nContent-Length: 5\r\nX-One:  1 \t\r\n\r\nhello", "200 content-length=5,x-one=1,:hello;+"},
		{"GET", "HTTP/1.1 200\r\nContent-Length: 0\r\n\r\n", "200 content-length=0,:;+"},
		{"GET", "HTTP/1.1 200 \r\nTransfer-Encoding: chunked\r\n\r\n5;a=b\r\nhello\r\n1\r\n!\r\n0\r\nX-T: 1\r\n\r\n", "200 :hello!;+"},
		{"GET", "HTTP/1.1 100 Continue\r\n\r\nHTTP/1.1 103 Early Hints\r\nLink: a\r\n\r\nHTTP/1.1 204 No Content\r\n\r\n", "204 :;+"},
		{"HEAD", "HTTP/1.1 200 OK\r\nContent-Length: 5000\r\n\r\n", "200 content-length=5000,:;+"},
		{"HEAD", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n", "200 :;+"},
		{"GET", "HTTP/1.1 304 Not Modified\r\nContent-Length: 9\r\n\r\n", "304 content-length=9,:;+"},
		{"GET", "HTTP/1.1 200 OK\r\nConnection: x, Close\r\nContent-Length: 1\r\n\r\na", "200 content-length=1,:a;"},
		{"GET", "HTTP/1.0 200 OK\r\nContent-Length: 1\r\n\r\na", "200 content-length=1,:a;"},
		{"GET", "HTTP/1.0 200 OK\r\nConnection: keep-alive\r\nContent-Length: 1\r\n\r\na", "200 content-length=1,:a;+"},
		{"GET", "HTTP/1.1 200 OK\r\n\r\nall of it", "200 :all of it;", true},
		{"GET", "HTTP/1.1 200 OK\r\n\r\n", "200 :;", true},
		{"GET", "HTTP/1.1 200 OK\r\n\r\nmore than twenty bytes", "", true},
		{"GET", "", "connection_reset;", true},
		{"GET", "HTTP/1.1 200 OK\r\nConte", "connection_reset;", true},
		{"GET", "HTTP/1.1 200 OK\r\nContent-Length: 5\r\n\r\nhel", "200 content-length=5,:helconnection_reset;", true},
		{"GET", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n3\r\nhel\r\n", "200 :helconnection_reset;", true},
		{"GET", "HTTP/1.1 101 Switching Protocols\r\nUpgrade: x\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/2.0 200 OK\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.1 20 OK\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.1 2000 OK\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.1  200 OK\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.1 099 No\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.1 200 O\x01K\r\n\r\n", "protocol_error;"},
		{"GET", "\r\nHTTP/1.1 200 OK\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.1 200 OK\nContent-Length: 0\n\n", "protocol_error;"},
		{"GET", "HTTP/1.1 200 OK\r\nA: 1\r\n folded\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.1 200 OK\r\nA : 1\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.1 200 OK\r\nA: 1\rB: 2\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.1 200 OK\r\nContent-Length: 1\r\nContent-Length: 1\r\n\r\na", "protocol_error;"},
		{"GET", "HTTP/1.1 200 OK\r\nContent-Length: +1\r\n\r\na", "protocol_error;"},
		{"GET", "HTTP/1.1 200 OK\r\nContent-Length: 1\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.1 200 OK\r\nTransfer-Encoding: gzip\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.0 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n", "protocol_error;"},
		{"GET", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\nx\r\n", "200 :protocol_error;"},
		{"GET", "HTTP/1.1 200 OK\r\nTransfer-Encoding: chunked\r\n\r\n15\r\n", "200 :no_space;"},
		{"GET", "HTTP/1.1 200 OK\r\nContent-Length: 21\r\n\r\n", "no_space;"},
		{"GET", "HTTP/1.1 200 OK\r\na:1\r\nb:1\r\nc:1\r\nd:1\r\ne:1\r\n\r\n", "no_space;"},
		{"GET", "HTTP/1.1 200 OK\r\na: 0123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789012345678901234567890123456789\r\n\r\n", "no_space;"},
	};

	auto dialogues(void) noexcept -> int {

		ca::str log{};
		int at = 0;
		for (const dialogue& d : DIALOGUES) {
			++at;
			for (ca::usz step = d.input.size() + 1U; step != 0U; --step) {
				if (!play(d.method, d.input, step, d.closes, log))
					return 90;
				if (d.log.empty() ? !log.ends_with("no_space;") : log.view() != d.log)
					return at;
			}
		}
		return log.cleanup() ? 0 : 91;
	}

	template <typename E>
	auto wrote(E& engine, const ca::sv::str text) noexcept -> bool {

		const bool same = ca::sv::str{engine.output().data(), engine.output().size()} == text;
		engine.sent(engine.output().size());
		return same;
	}

	auto comes(engine_type& engine, const response_event_kind kind) noexcept -> bool {

		auto event = engine.next_event();
		return event && *event && (*event)->kind() == kind;
	}

	auto quiet(engine_type& engine) noexcept -> bool {

		auto event = engine.next_event();
		return event && !*event;
	}

	/* The current exchange gets an empty response. */
	auto answered(engine_type& engine) noexcept -> bool {

		constexpr ca::sv::str response = "HTTP/1.1 200 OK\r\nContent-Length: 0\r\n\r\n";
		return engine.receive(response) == response.size() && comes(engine, response_event_kind::response) && comes(engine, response_event_kind::end);
	}

	auto requests(void) noexcept -> int {

		auto made = engine_type::make({.output_buffer = 512U});
		if (!made)
			return 101;
		engine_type& engine = *made;
		if (engine.begin("GE T", "/", "h", {}, 0U) || engine.begin("GET", "", "h", {}, 0U) || engine.begin("GET", "/a b", "h", {}, 0U) || engine.begin("GET", "/#f", "h", {}, 0U)
			|| engine.begin("GET", "*", "h", {}, 0U) || engine.begin("GET", "http://h/", "h", {}, 0U) || engine.begin("GET", "/", "", {}, 0U) || engine.begin("GET", "/", "h\r\na: b", {}, 0U)
			|| engine.begin("CONNECT", "/", "h", {}, 0U))
			return 102;
		for (const ca::sv::str name : {"Host", "Content-Length", "Transfer-Encoding", "Connection", "Upgrade", "Expect", "TE", "a b", ""})
			if (engine.begin("GET", "/", "h", {{name, "1"}}, 0U))
				return 103;
		if (engine.begin("GET", "/", "h", {{"a", "1\r\nb: 2"}}, 0U) || !engine.output().empty() || !engine.is_ready())
			return 104;
		char big[600] = {};
		for (char& c : big)
			c = 'a';
		if (auto r = engine.begin("GET", "/", "h", {{"a", ca::sv::str{big, sizeof(big)}}}, 0U); r || r.error() != ca::errc::no_space)
			return 105;

		auto one = engine.begin("GET", "/a?b=c", "example.org:81", {{"Accept", "*/*"}}, 0U);
		if (!one || engine.is_ready() || !engine.finish(*one) || engine.finish(*one) || !wrote(engine, "GET /a?b=c HTTP/1.1\r\nhost: example.org:81\r\naccept: */*\r\n\r\n"))
			return 106;
		if (auto busy = engine.begin("GET", "/", "h", {}, 0U); busy || busy.error() != ca::errc::busy)
			return 107;
		if (!answered(engine) || !engine.is_ready())
			return 108;
		if (auto late = engine.finish(*one); late || late.error() != ca::errc::not_connected)
			return 109;

		auto two = engine.begin("POST", "/", "h", {}, 5U);
		if (!two || *two == *one || engine.finish(*two) || engine.send(*two, ca::sv::str{"123456"}) || !engine.send(*two, ca::sv::str{"12345"}) || !engine.finish(*two) || !wrote(engine, "POST / HTTP/1.1\r\nhost: h\r\ncontent-length: 5\r\n\r\n12345") || !answered(engine))
			return 110;
		auto three = engine.begin("PUT", "/", "h", {}, ca::nullopt);
		if (!three || !engine.send(*three, ca::sv::str{"0123456789abcdefg"}) || !engine.finish(*three) || !wrote(engine, "PUT / HTTP/1.1\r\nhost: h\r\ntransfer-encoding: chunked\r\n\r\n11\r\n0123456789abcdefg\r\n0\r\n\r\n") || !answered(engine))
			return 111;
		auto four = engine.begin("POST", "/", "h", {}, 0U);
		if (!four || !engine.finish(*four) || !wrote(engine, "POST / HTTP/1.1\r\nhost: h\r\ncontent-length: 0\r\n\r\n") || !answered(engine))
			return 112;

		auto five = engine.begin("POST", "/", "h", {}, 1000U);
		if (!five)
			return 113;
		ca::usz sent = 0U;
		for (int i = 0; i < 100 && sent != 1000U; ++i) {
			auto some = engine.send(*five, ca::sv::str{big, 1000U - sent < sizeof(big) ? 1000U - sent : sizeof(big)});
			if (!some)
				return 114;
			sent += *some;
			engine.sent(engine.output().size() < 100U ? engine.output().size() : 100U);
		}
		if (sent != 1000U || !engine.finish(*five))
			return 115;
		engine.sent(engine.output().size());
		if (!answered(engine) || !engine.is_ready())
			return 116;

		auto early = engine.begin("POST", "/", "h", {}, 1000U);
		if (!early || !answered(engine) || engine.is_ready() || !engine.is_finished() || !engine.output().empty())
			return 117;
		return engine.cleanup() ? 0 : 118;
	}

	auto holding(void) noexcept -> int {

		auto made = engine_type::make({.max_head = 64U, .input_buffer = 64U});
		if (!made)
			return 121;
		engine_type engine{static_cast<engine_type&&>(*made)};
		auto stream = engine.begin("GET", "/", "h", {}, 0U);
		if (!stream || !engine.finish(*stream))
			return 122;
		engine.sent(engine.output().size());
		constexpr ca::sv::str head = "HTTP/1.1 200 OK\r\nContent-Length: 200\r\n\r\n";
		if (engine.receive(head) != head.size() || !comes(engine, response_event_kind::response))
			return 123;
		char bytes[200] = {};
		ca::usz fed = engine.receive(ca::sv::str{bytes, sizeof(bytes)});
		if (fed == 0U || fed >= sizeof(bytes) || !comes(engine, response_event_kind::body) || engine.wants_input() || !quiet(engine))
			return 124;
		if (engine.consume(*stream, fed + 1U) || !engine.consume(*stream, fed) || !engine.wants_input())
			return 125;
		ca::usz held = 0U;
		while (fed != sizeof(bytes)) {
			const ca::usz some = engine.receive(ca::sv::str{bytes, sizeof(bytes) - fed});
			auto event = engine.next_event();
			if (some == 0U || !event || !*event || (*event)->kind() != response_event_kind::body)
				return 126;
			 fed += some;
			held = (*event)->body().size();
			if (fed != sizeof(bytes) && !engine.consume(*stream, held))
				return 127;
		}
		if (!quiet(engine) || !engine.consume(*stream, held) || !comes(engine, response_event_kind::end) || !engine.is_ready())
			return 128;
		if (engine.receive(ca::sv::str{"x"}) != 1U || engine.is_ready() || !engine.is_finished() || engine.begin("GET", "/", "h", {}, 0U))
			return 129;
		return engine.cleanup() ? 0 : 130;
	}

	/* Between two exchanges, with a buffer the last head filled: bytes nobody asked for are still
	   taken, and end the connection. */
	auto unasked(void) noexcept -> int {

		constexpr ca::usz SIZE = 256U;
		char response[SIZE];
		const ca::sv::str start = "HTTP/1.1 204 No Content\r\nx: ";
		for (ca::usz i = 0U; i < SIZE; ++i)
			response[i] = i < start.size() ? start[i] : (i < SIZE - 4U ? 'a' : "\r\n\r\n"[i - (SIZE - 4U)]);
		auto engine = engine_type::make({.max_head = SIZE, .input_buffer = SIZE});
		if (!engine)
			return 131;
		auto stream = engine->begin("GET", "/", "h", {}, 0U);
		if (!stream || !engine->finish(*stream))
			return 132;
		engine->sent(engine->output().size());
		if (engine->receive(ca::sv::str{response, SIZE}) != SIZE || !comes(*engine, response_event_kind::response) || !comes(*engine, response_event_kind::end) || !engine->is_ready())
			return 133;
		if (engine->receive(ca::sv::str{"H"}) != 1U || engine->is_ready() || !engine->is_finished() || engine->begin("GET", "/", "h", {}, 0U))
			return 134;
		return engine->cleanup() ? 0 : 135;
	}

	/* Both engines, face to face. */
	auto facing(void) noexcept -> int {

		auto client = engine_type::make();
		auto server = ca::http::h1_engine<>::make();
		if (!client || !server)
			return 141;
		for (ca::u64 i = 1U; i < 4U; ++i) {
			auto stream = client->begin("POST", "/echo", "h", {{"x", "y"}}, i == 2U ? ca::optional<ca::u64>{} : ca::optional<ca::u64>{4U});
			if (!stream || !client->send(*stream, ca::sv::str{"ping"}) || !client->finish(*stream))
				return 142;
			const ca::span<const char> request = client->output();
			if (server->receive(request.bytes()) != request.size())
				return 143;
			client->sent(request.size());
			for (bool answered = false; !answered;) {
				auto event = server->next_event();
				if (!event || !*event)
					return 144;
				const ca::http::event& e = **event;
				if (e.kind() == ca::http::event_kind::request && (e.request().method() != "POST" || e.request().path() != "/echo" || e.request().authority() != "h" || e.request().fields().get("x").value_or("") != "y"))
					return 145;
				if (e.kind() == ca::http::event_kind::body && (text_of(e.body()) != "ping" || !server->consume(e.stream(), 4U)))
					return 146;
				if (e.kind() == ca::http::event_kind::end) {
					answered = true;
					if (i == 3U ? !server->begin(e.stream(), 201U, {}) || !server->send(e.stream(), ca::sv::str{"pong"}) || !server->finish(e.stream()) : !server->respond(e.stream(), 201U, {}, "pong"))
						return 147;
				}
			}
			const ca::span<const char> response = server->output();
			if (client->receive(response.bytes()) != response.size())
				return 148;
			server->sent(response.size());
			auto head = client->next_event();
			if (!head || !*head || (*head)->response().status() != 201U)
				return 149;
			auto body = client->next_event();
			if (!body || !*body || text_of((*body)->body()) != "pong" || !client->consume(*stream, 4U) || !comes(*client, response_event_kind::end) || !client->is_ready())
				return 150;
		}
		return client->cleanup() && server->cleanup() ? 0 : 151;
	}

} // namespace

auto main(void) -> int {

	if (const int failed = dialogues(); failed != 0)
		return failed;
	if (const int failed = requests(); failed != 0)
		return failed;
	if (const int failed = holding(); failed != 0)
		return failed;
	if (const int failed = unasked(); failed != 0)
		return failed;
	return facing();
}
