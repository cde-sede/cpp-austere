// expect: exit 0
// link: both
// ca::http::h2_engine: what it reports and answers for well-formed, malformed and hostile frames, in
// one piece and byte by byte; many exchanges at once, both flow controls, trailers, cookies, limits.
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "5-collections/format/format_append.hpp"
#include "5-collections/http/h2_engine.hpp"
#include "5-collections/http/status_of.hpp"
#include "5-collections/string/str.hpp"
#include "http/h2_peer.hpp"

namespace {

	using ca::http::event_kind;
	using ca::http::h2_engine;
	using http_test::END_HEADERS;
	using http_test::END_STREAM;
	using http_test::h2_frame;
	using http_test::h2_reader;
	using http_test::h2_writer;

	constexpr ca::http::engine_limits SMALL{.max_head = 512U, .max_fields = 8U, .max_body = 1000U, .input_buffer = 64U, .output_buffer = 512U, .max_streams = 3U, .stream_buffer = 64U};

	auto failed_with(const ca::result<void>& done, const ca::error why) noexcept -> bool {
		return !done && done.error() == why;
	}

	/* Answers "ok" at each end, but for paths that say otherwise. */
	auto answer(h2_engine<>& engine, const ca::http::event& e, ca::str& log) noexcept -> bool {
		switch (e.kind()) {
		case event_kind::request: {
			bool fine = static_cast<bool>(ca::format_append(log, "{}[{} {}?{}@{}", e.stream(), e.request().method(), e.request().path(), e.request().query(), e.request().authority()));
			for (const ca::http::field& f : e.request().fields())
				fine = fine && ca::format_append(log, "|{}={}", f.name(), f.value());
			fine = fine && log.append("] ");
			if (e.request().path() == "/early")
				fine = fine && engine.respond(e.stream(), 403U, {}, "no");
			return fine;
		}
		case event_kind::body:
			return ca::format_append(log, "{}+{} ", e.stream(), ca::sv::str{reinterpret_cast<const char*>(e.body().data()), e.body().size()}) && (e.request().path() == "/hold" || engine.consume(e.stream(), e.body().size()));
		case event_kind::end:
			if (!ca::format_append(log, "{}. ", e.stream()))
				return false;
			return e.request().path() == "/wait" || engine.respond(e.stream(), 200U, {{"X-Path", e.request().path()}}, "ok");
		case event_kind::cancelled:
			return static_cast<bool>(ca::format_append(log, "{}cancelled ", e.stream()));
		case event_kind::refused:
			return static_cast<bool>(ca::format_append(log, "{}refused ", e.stream()));
		}
		return false;
	}

	/* Gives engine what it can take of left, step bytes at a time, until it neither says nor takes
	   more. */
	auto run(h2_engine<>& engine, ca::sv::str left, const ca::usz step, ca::str& log, h2_reader& peer) noexcept -> bool {
		for (;;) {
			auto event = engine.next_event();
			const bool failed = !event;
			if (failed && !ca::format_append(log, "failed {} ", ca::http::status_of(event.error())))
				return false;
			if (!failed && *event) {
				if (!answer(engine, **event, log))
					return false;
				continue;
			}
			const ca::usz waiting = engine.output().size();
			if (!peer.read(ca::sv::str{engine.output().data(), waiting}))
				return false;
			engine.sent(waiting);
			if (failed)
				return engine.is_finished();
			const ca::usz taken = engine.receive(left.prefix(step));
			left = left.without_prefix(taken);
			if (taken == 0U && waiting == 0U)
				return left.empty();
		}
	}

	/* Whether a connection given sent reports log and answers said, however it is cut. */
	auto gives(const h2_writer& sent, const ca::sv::str log, const ca::sv::str said) noexcept -> bool {
		bool fine = true;
		for (const ca::usz step : {ca::usz{100000U}, ca::usz{1U}, ca::usz{7U}}) {
			auto engine = h2_engine<>::make(SMALL);
			ca::str got{};
			h2_reader peer{};
			fine = fine && engine && run(*engine, sent.text, step, got, peer) && got == log && peer.said == said;
			fine = engine && engine->cleanup() && engine->cleanup() && got.cleanup() && peer.cleanup() && fine;
		}
		return fine;
	}

	/* As gives, for frames after a greeting, whose answers are left out of said. */
	template <typename F>
	auto after_hello(F&& write, const ca::sv::str log, const ca::sv::str said) noexcept -> bool {
		h2_writer sent{};
		write(sent.hello());
		ca::str whole{};
		bool fine = whole.append("S 0^983041 s ") && whole.append(said);
		fine = fine && gives(sent, log, whole);
		return sent.text.cleanup() && whole.cleanup() && fine;
	}

	auto exchanges(void) noexcept -> int {

		if (!after_hello([](h2_writer& w) { w.request(1U, "GET", "/a?b=c", true); }, "1[GET /a?b=c@h] 1. ", "1:200 x-path=/a content-length=2 1+2. "))
			return 1;
		if (!after_hello([](h2_writer& w) { w.request(1U, "POST", "/a", false).request(3U, "POST", "/b", false).data(3U, "three", true).data(1U, "o", false).data(1U, "", false).data(1U, "ne", true); }, "1[POST /a?@h] 3[POST /b?@h] 3+three 3. 1+o 1+ne 1. ", "3:200 x-path=/b content-length=2 3+2. 1:200 x-path=/a content-length=2 1+2. "))
			return 2;
		if (!after_hello([](h2_writer& w) { w.request(1U, "HEAD", "/", true); }, "1[HEAD /?@h] 1. ", "1:200 x-path=/ content-length=2. "))
			return 3;
		if (!after_hello([](h2_writer& w) { w.fields(1U, END_HEADERS | END_STREAM, {{":method", "GET"}, {":path", "/"}, {":scheme", "https"}, {"cookie", "a=1"}, {"x", "y"}, {"host", "me"}, {"cookie", "b=2"}, {"te", "trailers"}}); }, "1[GET /?@me|cookie=a=1; b=2|x=y|te=trailers] 1. ", "1:200 x-path=/ content-length=2 1+2. "))
			return 4;
		if (!after_hello([](h2_writer& w) { w.request(1U, "POST", "/", false).data(1U, "x", false).fields(1U, END_HEADERS | END_STREAM, {{"check", "sum"}}); }, "1[POST /?@h] 1+x 1. ", "1:200 x-path=/ content-length=2 1+2. "))
			return 5;
		if (!after_hello([](h2_writer& w) { w.frame(h2_frame::headers, END_STREAM, 1U, "\x82\x86").frame(h2_frame::continuation, 0U, 1U, "").frame(h2_frame::continuation, END_HEADERS, 1U, "\x84\x41\x01h"); }, "1[GET /?@h] 1. ", "1:200 x-path=/ content-length=2 1+2. "))
			return 6;
		if (!after_hello([](h2_writer& w) { w.frame(h2_frame::headers, END_HEADERS | 0x28U, 1U, ca::sv::str{"\x02\0\0\0\0\x10\x82\x86\x84\x41\x01h\0\0", 14U}).frame(h2_frame::data, 9U, 1U, ca::sv::str{"\x03hi\0\0\0", 6U}); }, "1[GET /?@h] 1+hi 1. ", "1:200 x-path=/ content-length=2 1+2. "))
			return 7;
		if (!after_hello([](h2_writer& w) { w.fields(1U, END_HEADERS, {{":method", "POST"}, {":path", "/"}, {":scheme", "http"}, {":authority", "h"}, {"expect", "100-continue"}, {"content-length", "2"}}).data(1U, "hi", true); }, "1[POST /?@h|content-length=2] 1+hi 1. ", "1:100 1:200 x-path=/ content-length=2 1+2. "))
			return 8;
		if (!after_hello([](h2_writer& w) { w.request(1U, "POST", "/early", false).data(1U, "late", false).data(1U, "", true).request(3U, "GET", "/", true); }, "1[POST /early?@h] 3[GET /?@h] 3. ", "1:403 content-length=2 1+2. 1!0 3:200 x-path=/ content-length=2 3+2. "))
			return 9;
		if (!after_hello([](h2_writer& w) { w.frame(h2_frame::ping, 0U, 0U, "12345678").frame(h2_frame::ping, 1U, 0U, "12345678").frame(static_cast<h2_frame>(77U), 5U, 9U, "?").frame(h2_frame::priority, 0U, 5U, "12345").request(1U, "GET", "/", true); }, "1[GET /?@h] 1. ", "P 1:200 x-path=/ content-length=2 1+2. "))
			return 10;
		if (!after_hello([](h2_writer& w) { w.request(1U, "POST", "/", false).reset(1U, 8U).data(1U, "x", true).request(3U, "GET", "/", true).window(1U, 5U).reset(1U, 0U); }, "1[POST /?@h] 1cancelled 3[GET /?@h] 3. ", "3:200 x-path=/ content-length=2 3+2. "))
			return 11;
		return 0;
	}

	auto refusals(void) noexcept -> int {

		const auto fields = [](const ca::initializer_list<ca::http::field> list, const ca::sv::str said) noexcept -> bool {
			return after_hello([&](h2_writer& w) { w.fields(1U, END_HEADERS | END_STREAM, list); }, "", said);
		};
		if (!fields({{":method", "GET"}, {":path", "/"}}, "1!1 ") || !fields({{":method", "GET"}, {":path", ""}, {":scheme", "http"}}, "1!1 ") || !fields({{":method", "GET"}, {":path", "/"}, {":scheme", "http"}}, "1!1 "))
			return 21;
		const ca::http::field wrong[] = {{"connection", "close"}, {"transfer-encoding", "chunked"}, {"te", "gzip"}, {"x", " y"}, {"x", "a\nb"}, {"a b", "c"}, {":status", "200"}, {":path", "/"}, {"content-length", "1"}, {"content-length", "z"}, {"host", "other"}};
		for (const ca::http::field& f : wrong)
			if (!fields({{":method", "GET"}, {":path", "/"}, {":scheme", "http"}, {":authority", "h"}, f}, "1!1 "))
				return 22;
		if (!fields({{":method", "GET"}, {":path", "/"}, {"x", "y"}, {":scheme", "http"}, {":authority", "h"}}, "1!1 ") || !fields({{":method", "CONNECT"}, {":authority", "h"}}, "1:501. ") || !fields({{":method", "GET"}, {":path", "/#a"}, {":scheme", "http"}, {":authority", "h"}}, "1!1 "))
			return 23;
		if (!after_hello([](h2_writer& w) { w.frame(h2_frame::headers, 5U, 1U, "\x82\x86\x84\x41\x01h\x40\x01X\x01y"); }, "", "1!1 "))
			return 24;
		if (!fields({{":method", "GET"}, {":path", "/"}, {":scheme", "http"}, {":authority", "h"}, {"1", ""}, {"2", ""}, {"3", ""}, {"4", ""}, {"5", ""}}, "1:431. "))
			return 25;
		if (!after_hello([](h2_writer& w) { w.fields(1U, END_HEADERS, {{":method", "PUT"}, {":path", "/"}, {":scheme", "http"}, {":authority", "h"}, {"content-length", "1001"}}).request(3U, "GET", "/", true); }, "3[GET /?@h] 3. ", "1:413. 1!0 3:200 x-path=/ content-length=2 3+2. "))
			return 26;
		if (!after_hello([](h2_writer& w) { w.fields(1U, END_HEADERS, {{":method", "PUT"}, {":path", "/"}, {":scheme", "http"}, {":authority", "h"}, {"content-length", "3"}}).data(1U, "four", true); }, "1[PUT /?@h|content-length=3] 1refused ", "1!1 "))
			return 27;
		if (!after_hello([](h2_writer& w) { w.fields(1U, END_HEADERS, {{":method", "PUT"}, {":path", "/"}, {":scheme", "http"}, {":authority", "h"}, {"content-length", "3"}}).data(1U, "2", true); }, "1[PUT /?@h|content-length=3] 1refused ", "1!1 "))
			return 28;
		if (!after_hello([](h2_writer& w) { w.request(1U, "GET", "/wait", true).request(3U, "GET", "/wait", true).request(5U, "GET", "/wait", true).request(7U, "GET", "/", true); }, "1[GET /wait?@h] 1. 3[GET /wait?@h] 3. 5[GET /wait?@h] 5. ", "7!7 "))
			return 29;
		if (!after_hello([](h2_writer& w) { w.request(1U, "PUT", "/hold", false).data(1U, "0123456789012345678901234567890123456789012345678901234567890123", false).data(1U, "x", false); }, "1[PUT /hold?@h] 1+0123456789012345678901234567890123456789012345678901234567890123 1refused ", "1!3 "))
			return 30;
		if (!after_hello([](h2_writer& w) { w.request(1U, "GET", "/wait", true).data(1U, "x", false); }, "1[GET /wait?@h] 1. 1refused ", "1!5 "))
			return 31;
		return 0;
	}

	auto failures(void) noexcept -> int {

		const auto fails = [](auto&& write, const ca::sv::str said) noexcept -> bool {
			return after_hello(write, "failed 400 ", said);
		};
		if (!fails([](h2_writer& w) { w.data(1U, "", false); }, "G1/0 ") || !fails([](h2_writer& w) { w.request(2U, "GET", "/", true); }, "G1/0 ") || !fails([](h2_writer& w) { w.request(0U, "GET", "/", true); }, "G1/0 "))
			return 41;
		if (!fails([](h2_writer& w) { w.frame(h2_frame::headers, 5U, 1U, "\xff\xff"); }, "G9/0 ") || !fails([](h2_writer& w) { w.frame(h2_frame::headers, 0U, 1U, "\x82").frame(h2_frame::ping, 0U, 0U, "12345678"); }, "G1/0 ") || !fails([](h2_writer& w) { w.frame(h2_frame::continuation, 4U, 1U, "\x82"); }, "G1/0 "))
			return 42;
		if (!fails([](h2_writer& w) { w.setting(4U, 0x80000000U); }, "G3/0 ") || !fails([](h2_writer& w) { w.setting(5U, 1U); }, "G1/0 ") || !fails([](h2_writer& w) { w.setting(2U, 2U); }, "G1/0 ") || !fails([](h2_writer& w) { w.frame(h2_frame::settings, 0U, 0U, "12345"); }, "G6/0 ") || !fails([](h2_writer& w) { w.frame(h2_frame::settings, 0U, 1U, ""); }, "G1/0 "))
			return 43;
		if (!fails([](h2_writer& w) { w.window(0U, 0U); }, "G1/0 ") || !fails([](h2_writer& w) { w.window(0U, 0x7FFFFFFFU); }, "G3/0 ") || !fails([](h2_writer& w) { w.window(1U, 1U); }, "G1/0 ") || !fails([](h2_writer& w) { w.reset(1U, 1U); }, "G1/0 ") || !fails([](h2_writer& w) { w.frame(h2_frame::push_promise, 4U, 1U, "1234"); }, "G1/0 ") || !fails([](h2_writer& w) { w.frame(h2_frame::headers, 13U, 1U, "\x7f"); }, "G1/0 "))
			return 44;
		h2_writer bad{};
		http_test::put(bad.text, "GET / HTTP/1.1\r\n");
		if (!gives(bad, "failed 400 ", "S 0^983041 G1/0 ") || !bad.text.cleanup())
			return 45;
		h2_writer early{};
		http_test::put(early.text, ca::sv::str{ca::http::impl::H2_PREFACE, 24U});
		early.frame(h2_frame::ping, 0U, 0U, "12345678");
		if (!gives(early, "failed 400 ", "S 0^983041 G1/0 ") || !early.text.cleanup())
			return 46;
		return 0;
	}

	/* Peers that keep the engine busy for nothing are cut off. */
	auto abuses(void) noexcept -> int {

		for (int kind = 0; kind < 3; ++kind) {
			h2_writer sent{};
			sent.hello();
			if (kind == 0)
				for (ca::u32 i = 0U; i < 300U; ++i)
					sent.request(1U + 2U * i, "GET", "/wait", true).reset(1U + 2U * i, 8U);
			if (kind == 1)
				for (ca::u32 i = 0U; i < 11000U; ++i)
					sent.frame(h2_frame::ping, 0U, 0U, "12345678");
			if (kind == 2) {
				sent.frame(h2_frame::headers, 0U, 1U, "\x82");
				for (ca::u32 i = 0U; i < 600U; ++i)
					sent.frame(h2_frame::continuation, 0U, 1U, "\x82\x82");
			}
			auto engine = h2_engine<>::make(SMALL);
			ca::str log{};
			h2_reader peer{};
			if (!engine || !run(*engine, sent.text, 1000U, log, peer) || !log.ends_with("failed 429 ") || !peer.said.contains(" G11/"))
				return 61 + kind;
			if (!engine->cleanup() || !log.cleanup() || !peer.cleanup() || !sent.text.cleanup())
				return 64;
		}
		return 0;
	}

	/* What the engine sends, with calls of its own: windows, a full output, ends. */
	auto responses(void) noexcept -> int {

		auto engine = h2_engine<>::make(SMALL);
		if (!engine)
			return 71;
		h2_engine<> e = ca::move(*engine);
		ca::str log{};
		h2_reader peer{};
		h2_writer w{};
		const auto exchange = [&]() noexcept -> bool {
			const bool fine = run(e, w.text, 5U, log, peer);
			w.text.clear();
			return fine;
		};
		char body[2000];
		for (char& c : body)
			c = 'b';

		w.hello().setting(4U, 10U).request(1U, "GET", "/wait", true).request(3U, "GET", "/wait", true);
		if (!exchange() || e.sendable(1U) != 0U || !failed_with(e.respond(9U, 200U, {}, ""), ca::errc::not_connected) || e.send(1U, ca::sv::str{"x"}).ok() || e.finish(1U).ok())
			return 72;
		if (!failed_with(e.respond(1U, 200U, {}, ca::sv::str{body, 11U}), ca::errc::no_space) || e.begin(1U, 200U, {{"a b", "c"}}).ok() || e.begin(1U, 100U, {}).ok())
			return 73;
		peer.said.clear();
		if (!e.begin(1U, 200U, {}, 30U) || e.begin(1U, 200U, {}).ok() || e.send(1U, ca::sv::str{body, 31U}).ok())
			return 74;
		auto sent = e.send(1U, ca::sv::str{body, 30U});
		if (!sent || *sent != 10U || e.finish(1U).ok() || !exchange() || peer.said != "1:200 content-length=30 1+10 ")
			return 75;
		w.window(1U, 5U);
		if (!exchange() || e.sendable(1U) != 5U || !e.send(1U, ca::sv::str{body, 5U}))
			return 76;
		w.setting(4U, 5U);
		if (!exchange() || e.sendable(1U) != 0U)
			return 77;
		w.window(1U, 15U);
		if (!exchange() || e.sendable(1U) != 10U)
			return 78;
		w.window(1U, 1000U);
		peer.said.clear();
		if (!exchange() || !e.send(1U, ca::sv::str{body, 15U}) || !e.finish(1U) || !exchange() || peer.said != "1+15. ")
			return 79;

		peer.said.clear();
		peer.bytes = 0U;
		w.window(3U, 100000U);
		if (!exchange() || !e.begin(3U, 200U, {}))
			return 80;
		ca::usz total = 0U;
		while (total != 20000U) {
			auto part = e.send(3U, ca::sv::str{body, ca::min(sizeof(body), 20000U - total)});
			if (!part || !exchange())
				return 81;
			total += *part;
		}
		if (!e.finish(3U) || !exchange() || peer.bytes != 20000U || !peer.said.ends_with(" 3+0. "))
			return 82;

		peer.said.clear();
		log.clear();
		w.request(5U, "GET", "/wait", true).request(7U, "GET", "/wait", true).request(9U, "GET", "/wait", true);
		if (!exchange() || !e.respond(5U, 200U, {{"x", ca::sv::str{body, 300U}}}, "") || !e.respond(7U, 204U, {{"x", ca::sv::str{body, 300U}}}, "") || !e.reset(9U) || !exchange())
			return 83;
		if (!peer.said.contains("7:204 x=") || !peer.said.contains("5:200 x=") || !peer.said.contains("9!2 "))
			return 84;
		peer.said.clear();
		w.request(11U, "POST", "/wait", false).request(13U, "GET", "/wait", true);
		if (!exchange())
			return 85;
		e.close_after();
		w.request(15U, "GET", "/", true);
		if (!exchange() || peer.said != "G0/13 " || e.is_finished() || !e.respond(13U, 200U, {}, ""))
			return 86;
		log.clear();
		e.receive_end();
		if (!exchange() || log != "11cancelled " || !e.next_event() || !e.is_finished() || !peer.said.ends_with("13:200 content-length=0. "))
			return 87;
		return e.cleanup() && engine->cleanup() && log.cleanup() && peer.cleanup() && w.text.cleanup() ? 0 : 88;
	}

} // namespace

auto main(void) -> int {

	if (const int failed = exchanges(); failed != 0)
		return failed;
	if (const int failed = refusals(); failed != 0)
		return failed;
	if (const int failed = failures(); failed != 0)
		return failed;
	if (const int failed = abuses(); failed != 0)
		return failed;
	return responses();
}
