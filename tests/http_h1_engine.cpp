// expect: exit 0
// ca::http::h1_engine: what it reports for a connection's bytes, the same whole or split
// anywhere; the bytes it answers with (lengths, chunks, HEAD, 1.0, pipelining, 100-continue);
// flow control; misuse; dates.
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/format/format_append.hpp"
#include "5-collections/http/date.hpp"
#include "5-collections/http/engine_limits.hpp"
#include "5-collections/http/event.hpp"
#include "5-collections/http/h1_engine.hpp"
#include "5-collections/http/status_of.hpp"
#include "5-collections/string/str.hpp"

namespace {

	/* Feeds input to a new engine step bytes at a time, answering each request with its path, and
	   logs events to log and output to out. */
	auto play(const ca::sv::str input, const ca::usz step, ca::str& log, ca::str& out) noexcept -> bool {

		auto engine = ca::http::h1_engine<>::make({.max_head = 256U, .max_fields = 4U, .max_body = 20U, .input_buffer = 64U, .output_buffer = 512U});
		if (!engine || !log.resize(0U) || !out.resize(0U))
			return false;
		ca::sv::str left = input;
		bool ended = false;
		for (ca::u32 idle = 0U; idle < 3U;) {
			auto event = engine->next_event();
			if (!event) {
				if (!ca::format_append(log, "refused {};", ca::http::status_of(event.error())))
					return false;
			}
			else if (*event) {
				idle = 0U;
				const ca::http::event& e = **event;
				bool fine = true;
				switch (e.kind()) {
				case ca::http::event_kind::request:
					fine = static_cast<bool>(ca::format_append(log, "{} {} {}? {}@", e.request().method(), e.request().path(), e.request().query(), e.request().authority()));
					for (const ca::http::field& f : e.request().fields())
						fine = fine && ca::format_append(log, "{}={},", f.name(), f.value());
					fine = fine && log.append(":");
					break;
				case ca::http::event_kind::body:
					fine = log.append(ca::sv::str{reinterpret_cast<const char*>(e.body().data()), e.body().size()}) && engine->consume(e.stream(), e.body().size());
					break;
				case ca::http::event_kind::end:
					fine = log.append(";") && engine->respond(e.stream(), 200U, {{"X-Path", e.request().path()}}, "ok");
					break;
				case ca::http::event_kind::cancelled:
				case ca::http::event_kind::refused:
					return false;
				}
				if (!fine)
					return false;
				continue;
			}
			if (!out.append(ca::sv::str{engine->output().data(), engine->output().size()}))
				return false;
			engine->sent(engine->output().size());
			const ca::usz taken = engine->receive(left.prefix(step));
			left = left.without_prefix(taken);
			if (left.empty() && !ended) {
				engine->receive_end();
				ended = true;
			}
			idle += taken == 0U ? 1U : 0U;
		}
		return engine->is_finished() && engine->cleanup();
	}

	struct dialogue final {
		ca::sv::str input;
		ca::sv::str log;
	};

	constexpr dialogue DIALOGUES[] = {
		{"GET /a?b=c HTTP/1.1\r\nHost: h:1\r\nX-One:  1 \t\r\n\r\n", "GET /a b=c? h:1@x-one=1,:;"},
		{"\r\nGET / HTTP/1.1\r\nHost: h\r\n\r\nGET /2 HTTP/1.1\r\nhost: h\r\n\r\n", "GET / ? h@:;GET /2 ? h@:;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nContent-Length: 5\r\n\r\nhelloGET /2 HTTP/1.1\r\nHost: h\r\n\r\n", "POST / ? h@content-length=5,:hello;GET /2 ? h@:;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nTransfer-Encoding: Chunked\r\n\r\n5;a=\"b\"\r\nhello\r\n0a\r\n0123456789\r\n0\r\nX-T: 1\r\n\r\nGET /2 HTTP/1.1\r\nHost: h\r\n\r\n", "POST / ? h@:hello0123456789;GET /2 ? h@:;"},
		{"GET http://x.org/p?q HTTP/1.1\r\nHost: h\r\n\r\n", "GET /p q? x.org@:;"},
		{"GET http://x.org?q HTTP/1.1\r\nHost: h\r\n\r\n", "GET / q? x.org@:;"},
		{"OPTIONS * HTTP/1.1\r\nHost: h\r\n\r\n", "OPTIONS * ? h@:;"},
		{"GET / HTTP/1.1\r\nHost: h\r\nConnection: x, Close\r\n\r\nGET /2 HTTP/1.1\r\nHost: h\r\n\r\n", "GET / ? h@:;"},
		{"GET / HTTP/1.0\r\n\r\nGET /2 HTTP/1.0\r\n\r\n", "GET / ? @:;"},
		{"GET / HTTP/1.0\r\nConnection: keep-alive\r\n\r\nGET /2 HTTP/1.0\r\n\r\n", "GET / ? @:;GET /2 ? @:;"},
		{"GET / HTTP/1.1\r\nHost: h\r\n", ""},
		{"POST / HTTP/1.1\r\nHost: h\r\nContent-Length: 5\r\n\r\nhel", "POST / ? h@content-length=5,:helrefused 400;"},
		{"GET / HTTP/1.1\r\n\r\n", "refused 400;"},
		{"GET / HTTP/1.1\r\nHost: h\r\nHost: h\r\n\r\n", "refused 400;"},
		{"GET / HTTP/1.1\r\nHost: a b\r\n\r\n", "refused 400;"},
		{"GET / HTTP/1.1\nHost: h\n\n", "refused 400;"},
		{"GET / HTTP/1.1\r\nHost: h\r\nA: 1\rB: 2\r\n\r\n", "refused 400;"},
		{"GET / HTTP/1.1\r\nHost: h\r\nA: 1\r\n folded\r\n\r\n", "refused 400;"},
		{"GET / HTTP/1.1\r\nHost : h\r\n\r\n", "refused 400;"},
		{"GET / HTTP/1.1\r\nHost: h\r\n: v\r\n\r\n", "refused 400;"},
		{"GET / HTTP/1.1\r\nHost: h\r\nnocolon\r\n\r\n", "refused 400;"},
		{"GET  / HTTP/1.1\r\nHost: h\r\n\r\n", "refused 400;"},
		{"GET / HTTP/1.1 \r\nHost: h\r\n\r\n", "refused 400;"},
		{"GET /\r\nHost: h\r\n\r\n", "refused 400;"},
		{"GET /#f HTTP/1.1\r\nHost: h\r\n\r\n", "refused 400;"},
		{"GET * HTTP/1.1\r\nHost: h\r\n\r\n", "refused 400;"},
		{"PRI * HTTP/2.0\r\n\r\nSM\r\n\r\n", "refused 505;"},
		{"CONNECT h:1 HTTP/1.1\r\nHost: h\r\n\r\n", "refused 501;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nContent-Length: 3\r\nTransfer-Encoding: chunked\r\n\r\n0\r\n\r\n", "refused 400;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nContent-Length: 3\r\nContent-Length: 3\r\n\r\nabc", "refused 400;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nContent-Length: 3, 3\r\n\r\nabc", "refused 400;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nContent-Length: +3\r\n\r\nabc", "refused 400;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nContent-Length: 18446744073709551616\r\n\r\n", "refused 400;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nContent-Length: 21\r\n\r\n", "refused 413;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nTransfer-Encoding: gzip, chunked\r\n\r\n", "refused 501;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nTransfer-Encoding: chunked\r\nTransfer-Encoding: chunked\r\n\r\n", "refused 400;"},
		{"POST / HTTP/1.0\r\nTransfer-Encoding: chunked\r\n\r\n", "refused 400;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nTransfer-Encoding: chunked\r\n\r\n15\r\n", "POST / ? h@:refused 413;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nTransfer-Encoding: chunked\r\n\r\n10000000000000000\r\n", "POST / ? h@:refused 400;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nTransfer-Encoding: chunked\r\n\r\n2\nab\r\n", "POST / ? h@:refused 400;"},
		{"POST / HTTP/1.1\r\nHost: h\r\nTransfer-Encoding: chunked\r\n\r\n0x2\r\nab\r\n", "POST / ? h@:refused 400;"},
		{"GET / HTTP/1.1\r\nHost: h\r\nExpect: tea\r\n\r\n", "refused 417;"},
		{"GET / HTTP/1.1\r\nHost: h\r\na:1\r\nb:1\r\nc:1\r\nd:1\r\n\r\n", "GET / ? h@a=1,b=1,c=1,d=1,:;"},
		{"GET / HTTP/1.1\r\nHost: h\r\na:1\r\nb:1\r\nc:1\r\nd:1\r\ne:1\r\n\r\n", "refused 431;"},
	};

	auto dialogues(void) noexcept -> int {

		ca::str log{};
		ca::str out{};
		ca::str whole{};
		int at = 0;
		for (const dialogue& d : DIALOGUES) {
			++at;
			for (ca::usz step = d.input.size(); step != 0U; --step) {
				if (!play(d.input, step, log, out) || log.view() != d.log)
					return at;
				if (step == d.input.size() && (!whole.resize(0U) || !whole.append(out.view())))
					return 98;
				if (out.view() != whole.view())
					return 99;
			}
		}
		return log.cleanup() && out.cleanup() && whole.cleanup() ? 0 : 97;
	}

	/* Takes the engine's output, which must be text. */
	template <typename E>
	auto wrote(E& engine, const ca::sv::str text) noexcept -> bool {

		const bool same = ca::sv::str{engine.output().data(), engine.output().size()} == text;
		engine.sent(engine.output().size());
		return same;
	}

	/* Takes the next event, which must be of kind. */
	template <typename E>
	auto comes(E& engine, const ca::http::event_kind kind) noexcept -> bool {

		auto event = engine.next_event();
		return event && *event && (*event)->kind() == kind;
	}

	template <typename E>
	auto quiet(E& engine) noexcept -> bool {

		auto event = engine.next_event();
		return event && !*event;
	}

	auto responses(void) noexcept -> int {

		using ca::http::event_kind;
		auto made = ca::http::h1_engine<>::make({.input_buffer = 64U, .output_buffer = 512U});
		if (!made)
			return 101;
		ca::http::h1_engine<>& engine = *made;

		constexpr ca::sv::str GET = "GET / HTTP/1.1\r\nHost: h\r\n\r\n";
		if (engine.receive(GET) != GET.size() || !comes(engine, event_kind::request) || !comes(engine, event_kind::end) || !quiet(engine))
			return 102;
		if (engine.respond(1U, 200U, {{"Content-Length", "1"}}, "x").ok() || engine.respond(1U, 200U, {{"a", "1\r\nb: 2"}}, "x").ok()
			|| engine.respond(1U, 200U, {{"a b", "1"}}, "x").ok() || engine.respond(1U, 100U, {}, "").ok() || engine.respond(2U, 200U, {}, "").ok())
			return 103;
		char big[600] = {};
		if (auto r = engine.respond(1U, 200U, {}, ca::sv::str{big, sizeof(big)}); r || r.error() != ca::errc::no_space || !engine.output().empty())
			return 104;
		if (!engine.respond(1U, 200U, {{"Content-Type", "text/plain"}}, "hi") || engine.respond(1U, 200U, {}, "").ok())
			return 105;
		if (!wrote(engine, "HTTP/1.1 200 OK\r\ncontent-type: text/plain\r\ncontent-length: 2\r\n\r\nhi"))
			return 106;

		if (engine.receive(GET) != GET.size() || !comes(engine, event_kind::request) || !comes(engine, event_kind::end) || !engine.begin(2U, 404U, {}))
			return 107;
		auto sent = engine.send(2U, ca::sv::str{"0123456789abcdefg"});
		if (!sent || *sent != 17U || !engine.finish(2U))
			return 108;
		if (!wrote(engine, "HTTP/1.1 404 Not Found\r\ntransfer-encoding: chunked\r\n\r\n11\r\n0123456789abcdefg\r\n0\r\n\r\n"))
			return 109;

		constexpr ca::sv::str HEAD = "HEAD / HTTP/1.1\r\nHost: h\r\n\r\n";
		if (engine.receive(HEAD) != HEAD.size() || !comes(engine, event_kind::request) || !comes(engine, event_kind::end) || !engine.respond(3U, 200U, {}, "hello"))
			return 110;
		if (!wrote(engine, "HTTP/1.1 200 OK\r\ncontent-length: 5\r\n\r\n"))
			return 111;
		if (engine.receive(GET) != GET.size() || !comes(engine, event_kind::request) || !comes(engine, event_kind::end) || !engine.respond(4U, 204U, {}, ""))
			return 112;
		if (!wrote(engine, "HTTP/1.1 204 No Content\r\n\r\n"))
			return 113;

		constexpr ca::sv::str ASK = "PUT / HTTP/1.1\r\nHost: h\r\nExpect: 100-continue\r\nContent-Length: 100\r\n\r\n";
		if (engine.receive(ASK) != ASK.size() || !comes(engine, event_kind::request) || !quiet(engine) || !wrote(engine, "HTTP/1.1 100 Continue\r\n\r\n"))
			return 114;
		const ca::sv::str body{big, 100U};
		const ca::usz first = engine.receive(body);
		if (first == 0U || !comes(engine, event_kind::body))
			return 115;
		ca::usz held = first;
		while (held < 100U && engine.wants_input()) {
			const ca::usz more = engine.receive(body.without_prefix(held));
			held += more;
			if (more == 0U || !comes(engine, event_kind::body))
				return 116;
		}
		if (engine.consume(5U, held + 1U).ok() || !engine.consume(5U, held) || engine.consume(4U, 0U).ok())
			return 117;
		if (!engine.begin(5U, 200U, {}, 3U) || engine.send(5U, ca::sv::str{"four"}).ok() || engine.finish(5U).ok())
			return 118;
		if (auto n = engine.send(5U, ca::sv::str{"yes"}); !n || *n != 3U || !engine.finish(5U))
			return 119;
		if (engine.is_finished())
			return 120;
		if (!wrote(engine, "HTTP/1.1 200 OK\r\ncontent-length: 3\r\n\r\nyes"))
			return 121;
		if (held != 100U && engine.receive(body.without_prefix(held)) != 100U - held)
			return 122;

		if (!quiet(engine) || engine.receive(ASK) != ASK.size() || !comes(engine, event_kind::request) || !engine.respond(6U, 403U, {}, "no") || !quiet(engine))
			return 123;
		if (!wrote(engine, "HTTP/1.1 403 Forbidden\r\ncontent-length: 2\r\nconnection: close\r\n\r\nno") || !engine.is_finished() || engine.receive(GET) != 0U)
			return 124;
		return engine.cleanup() ? 0 : 125;
	}

	auto old_and_long(void) noexcept -> int {

		auto engine = ca::http::h1_engine<>::make({.output_buffer = 512U});
		constexpr ca::sv::str GET = "GET / HTTP/1.0\r\n\r\n";
		if (!engine || engine->receive(GET) != GET.size() || !comes(*engine, ca::http::event_kind::request) || !engine->begin(1U, 200U, {}))
			return 131;
		if (!wrote(*engine, "HTTP/1.1 200 OK\r\nconnection: close\r\n\r\n"))
			return 132;
		const char big[2000] = {};
		ca::usz sent = 0U;
		while (sent < sizeof(big)) {
			auto n = engine->send(1U, ca::sv::str{big + sent, sizeof(big) - sent});
			if (!n || engine->output().size() > 512U)
				return 133;
			sent += *n;
			engine->sent(*n == 0U ? engine->output().size() : 100U);
		}
		if (!engine->finish(1U) || engine->is_finished())
			return 134;
		engine->sent(engine->output().size());
		if (!quiet(*engine) || !engine->is_finished() || !engine->cleanup())
			return 135;
		return ca::http::h1_engine<>::make({.max_head = 1U}).ok() ? 136 : 0;
	}

} // namespace

auto main(void) -> int {

	if (const int failed = dialogues(); failed != 0)
		return failed;
	if (const int failed = responses(); failed != 0)
		return failed;
	if (const int failed = old_and_long(); failed != 0)
		return failed;
	if (ca::http::date{784111777}.view() != "Sun, 06 Nov 1994 08:49:37 GMT" || ca::http::date{}.view() != "Thu, 01 Jan 1970 00:00:00 GMT")
		return 141;
	return 0;
}
