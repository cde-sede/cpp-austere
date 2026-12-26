// expect: exit 0
// link: both
// ca::http::client over loopback, client and server on one thread: calls answered by
// ca::http::server, streamed both ways, held back, connections kept and evicted, calls started from
// on_close, aborted and stopped ones; and by a scripted peer: stale connections and what is sent
// again, early answers, truncated and broken responses, timeouts. fetch against a server on
// another thread.
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/error.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/read.hpp"
#include "3-system/file/write_all.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/net/accept.hpp"
#include "3-system/net/ipv4_endpoint.hpp"
#include "3-system/net/local_endpoint.hpp"
#include "3-system/net/tcp_listen.hpp"
#include "3-system/thread/thread.hpp"
#include "3-system/time/clock.hpp"
#include "3-system/time/now.hpp"
#include "5-collections/string/str.hpp"
#include "6-resources/io/reactor.hpp"
#include "6-resources/io/task.hpp"
#include "7-services/http/buffered_call.hpp"
#include "7-services/http/client.hpp"
#include "7-services/http/fetch.hpp"
#include "7-services/http/make_simple.hpp"
#include "7-services/http/server.hpp"

namespace {

	constexpr ca::i64 MILLISECOND = 1000000;
	constexpr ca::i64 PATIENCE = 5000 * MILLISECOND;
	constexpr ca::usz LARGE = 3000000U;

	template <typename F>
	auto until(ca::io::reactor& r, F&& reached) noexcept -> bool {
		const ca::i64 deadline = ca::sys::now(ca::sys::clock::monotonic) + PATIENCE;
		while (!reached())
			if (!r.run_once(MILLISECOND) || ca::sys::now(ca::sys::clock::monotonic) > deadline)
				return false;
		return true;
	}

	/* What one call of the tests does and saw. */
	struct record final {
		ca::usz upload{0U};
		bool holds{false};
		bool fails{false};
		bool aborts{false};
		ca::u32 status{0U};
		ca::usz received{0U};
		ca::usz held{0U};
		ca::u32 opened{0U};
		ca::u32 ended{0U};
		ca::u32 closed{0U};
		ca::error why{};
		ca::http::call* current{nullptr};
	};

	struct handler final {

		using context_type = record*;

		record* seen;
		ca::usz left;

		explicit handler(record* const r) noexcept
		: seen{r}, left{r->upload} {
			++seen->opened;
		}

		auto on_writable(ca::http::call& c) noexcept -> ca::result<void> {
			static const ca::byte bytes[65536] = {};
			while (left != 0U) {
				const ca::usz size = left < sizeof(bytes) ? left : sizeof(bytes);
				auto sent = c.send(ca::span<const ca::byte>{bytes, size});
				if (!sent)
					return sent.propagate();
				left -= *sent;
				if (*sent != size)
					return {};
			}
			return c.finish();
		}

		auto on_response(ca::http::call& c) noexcept -> ca::result<void> {
			seen->status = c.status();
			seen->current = &c;
			if (seen->aborts)
				c.abort();
			return seen->fails ? ca::result<void>{ca::failure{ca::errc::no_entry}} : ca::result<void>{};
		}

		auto on_body(ca::http::call& c, const ca::span<const ca::byte> bytes) noexcept -> ca::result<void> {
			seen->received += bytes.size();
			if (!seen->holds)
				return c.consume(bytes.size());
			seen->held += bytes.size();
			return {};
		}

		auto on_body_end(ca::http::call&) noexcept -> ca::result<void> {
			++seen->ended;
			return {};
		}

		auto on_close(const ca::result<void>& done) noexcept -> void {
			++seen->closed;
			seen->why = done ? ca::error{} : done.error();
		}
	};

	using client_type = ca::http::client<handler>;

	auto fine(const record& r) noexcept -> bool {
		return r.closed == 1U && r.ended == 1U && r.why == ca::error{};
	}

	auto broke(const record& r, const ca::error why) noexcept -> bool {
		return r.opened == 1U && r.closed == 1U && r.ended == 0U && r.why == why;
	}

	auto served(ca::io::reactor& r) noexcept -> int {

		ca::usz uploaded = 0U;
		auto answer = [&uploaded](ca::http::exchange& x, const ca::sv::str body) noexcept -> ca::result<void> {
			static const char zeros[LARGE] = {};
			uploaded = body.size();
			if (x.path() == "/large")
				return x.respond(200U, ca::sv::str{zeros, sizeof(zeros)});
			if (x.path() == "/echo")
				return x.respond(201U, {{"x-method", x.method()}, {"x-authority", x.authority()}, {"x-query", x.query()}}, body);
			return ca::http::refuse(404U);
		};
		auto server = ca::http::make_simple(r, ca::sys::ipv4_endpoint::loopback(0U), answer, {.limits = {.max_body = 1U << 24U}});
		if (!server || !server->start())
			return 1;
		auto endpoint = server->endpoint();
		auto client = client_type::make(r, {.max_connections = 2U});
		if (!endpoint || !client)
			return 2;

		for (int i = 0; i < 3; ++i) {
			record got{};
			auto id = client->start(*endpoint, {.target = "/echo?a"}, &got);
			if (!id || !client->find(*id) || got.closed != 0U || !until(r, [&] { return got.closed != 0U; }) || !fine(got) || got.status != 201U || client->find(*id))
				return 3;
			if (client->connections() != 1U || server->connections() != 1U || client->calls() != 0U)
				return 4;
		}
		record none{};
		if (!client->start(*endpoint, {.method = "HEAD", .target = "/large"}, &none) || !until(r, [&] { return none.closed != 0U; }) || !fine(none) || none.status != 200U || none.received != 0U)
			return 5;
		record missing{};
		if (!client->start(*endpoint, {.target = "/none"}, &missing) || !until(r, [&] { return missing.closed != 0U; }) || !fine(missing) || missing.status != 404U || client->connections() != 1U)
			return 6;

		ca::str body{};
		if (!body.resize(LARGE, 'b'))
			return 7;
		record whole{};
		if (!client->start(*endpoint, {.method = "POST", .target = "/echo", .body = body}, &whole) || !body.resize(0U) || !until(r, [&] { return whole.closed != 0U; }) || !fine(whole) || uploaded != LARGE || whole.received != LARGE)
			return 8;
		for (const bool announced : {true, false}) {
			record streamed{.upload = LARGE};
			if (!client->start(*endpoint, {.method = "PUT", .target = "/echo", .streamed = true, .length = announced ? ca::optional<ca::u64>{LARGE} : ca::optional<ca::u64>{}}, &streamed) || !until(r, [&] { return streamed.closed != 0U; }) || !fine(streamed) || uploaded != LARGE || streamed.received != LARGE)
				return 9;
		}

		record slow{.holds = true};
		if (!client->start(*endpoint, {.target = "/large"}, &slow) || !until(r, [&] { return slow.held != 0U; }))
			return 10;
		for (int i = 0; i < 20; ++i)
			if (!r.run_once(MILLISECOND))
				return 11;
		if (slow.received > 32768U || slow.closed != 0U)
			return 12;
		while (slow.received != LARGE) {
			const ca::usz before = slow.received;
			if (!slow.current->consume(slow.held))
				return 13;
			slow.held = 0U;
			if (!until(r, [&] { return slow.received != before; }))
				return 14;
		}
		for (int i = 0; i < 3; ++i)
			if (!r.run_once(MILLISECOND) || slow.ended != 0U)
				return 15;
		if (!slow.current->consume(slow.held) || !until(r, [&] { return slow.closed != 0U; }) || !fine(slow) || client->connections() != 1U)
			return 16;

		record failing{.fails = true};
		record aborting{.aborts = true};
		if (!client->start(*endpoint, {.target = "/large"}, &failing) || !client->start(*endpoint, {.target = "/large"}, &aborting) || client->connections() != 2U)
			return 17;
		record extra{};
		if (auto full = client->start(*endpoint, {}, &extra); full || full.error() != ca::errc::busy || extra.opened != 0U)
			return 18;
		if (!until(r, [&] { return failing.closed + aborting.closed == 2U; }) || !broke(failing, ca::errc::no_entry) || !broke(aborting, ca::errc::connection_aborted) || client->connections() != 0U)
			return 19;

		if (auto bad = client->start(*endpoint, {.target = "none"}, &extra); bad || bad.error() != ca::errc::invalid_argument || client->connections() != 0U)
			return 20;
		if (auto bad = client->start(*endpoint, {.fields = {{"Host", "h"}}}, &extra); bad || bad.error() != ca::errc::invalid_argument)
			return 21;
		if (client->start(*endpoint, {.body = "a", .streamed = true}, &extra) || client->start(*endpoint, {.length = 1U}, &extra) || extra.opened != 0U || client->calls() != 0U)
			return 22;

		record stopped{.holds = true};
		if (!client->start(*endpoint, {.target = "/large"}, &stopped) || !until(r, [&] { return stopped.held != 0U; }) || !client->cleanup() || !broke(stopped, ca::errc::connection_aborted))
			return 23;
		if (auto late = client->start(*endpoint, {}, &extra); late || late.error() != ca::errc::not_connected || !client->cleanup())
			return 24;
		return body.cleanup() && server->cleanup() ? 0 : 25;
	}

	/* Starts the next call each time one ends, from its reply. */
	struct chain final {
		ca::http::client<ca::http::buffered_call<chain>>* client;
		ca::sys::ipv4_endpoint endpoint;
		ca::u32 left;
		ca::u32 good{0U};
		ca::u32 most{0U};

		auto next(void) noexcept -> bool {
			return static_cast<bool>(client->start(endpoint, {.method = "POST", .target = "/", .fields = {{"x-a", "1"}}, .body = "ping"}, {this}));
		}

		auto operator()(ca::result<ca::http::reply<>>& outcome) noexcept -> void {
			good += outcome && outcome->status() == 200U && outcome->body() == "pingping" && outcome->field("X-B").value_or("") == "2" && outcome->fields().size() >= 2U ? 1U : 0U;
			if (left == 0U) {
				client->drain();
				return;
			}
			--left;
			if (!this->next())
				client->drain();
			most = client->connections() > most ? client->connections() : most;
		}
	};

	auto chained(ca::io::reactor& r) noexcept -> int {

		auto answer = [](ca::http::exchange& x, const ca::sv::str body) noexcept -> ca::result<void> {
			ca::str twice{};
			if (x.field("x-a").value_or("") != "1" || !twice.append(body) || !twice.append(body))
				return ca::http::refuse(400U);
			auto done = x.respond(200U, {{"x-b", "2"}}, twice);
			return twice.cleanup() ? done : ca::http::refuse(500U);
		};
		auto server = ca::http::make_simple(r, ca::sys::ipv4_endpoint::loopback(0U), answer);
		auto client = ca::http::client<ca::http::buffered_call<chain>>::make(r, {.max_connections = 1U});
		if (!server || !server->start() || !client)
			return 31;
		auto endpoint = server->endpoint();
		if (!endpoint)
			return 32;
		chain calls{&*client, *endpoint, 20U};
		if (!calls.next() || !until(r, [&] { return client->calls() == 0U && client->connections() == 0U; }) || calls.good != 21U || calls.most != 1U)
			return 33;
		return client->cleanup() && server->cleanup() ? 0 : 34;
	}

	/* A peer that does what a test tells it, on the same thread. */
	struct peer final {
		int listener{-1};
		int fd{-1};
		ca::sys::ipv4_endpoint endpoint{};

		auto open(void) noexcept -> bool {
			auto made = ca::sys::tcp_listen(ca::sys::ipv4_endpoint::loopback(0U), 8, ca::fs::nonblock_t::OPEN_VALUE);
			if (!made)
				return false;
			listener = *made;
			auto at = ca::sys::local_endpoint(listener);
			if (!at)
				return false;
			endpoint = *at;
			return true;
		}

		auto accept(ca::io::reactor& r) noexcept -> bool {
			return until(r, [&] {
				auto made = ca::sys::accept(listener, ca::fs::nonblock_t::OPEN_VALUE);
				if (made)
					fd = *made;
				return static_cast<bool>(made);
			});
		}

		/* Reads until what came ends with last. */
		auto hear(ca::io::reactor& r, ca::str& got, const ca::sv::str last) noexcept -> bool {
			if (!got.resize(0U))
				return false;
			return until(r, [&] {
				char buffer[4096];
				auto n = ca::sys::read(fd, buffer);
				return n && *n != 0U && got.append(ca::sv::str{buffer, *n}) && got.ends_with(last);
			});
		}

		auto say(const ca::sv::str text) noexcept -> bool {
			return static_cast<bool>(ca::sys::write_all(fd, text));
		}

		auto hang_up(void) noexcept -> bool {
			return static_cast<bool>(ca::sys::close(fd));
		}
	};

	constexpr ca::sv::str OK = "HTTP/1.1 200 OK\r\nContent-Length: 2\r\n\r\nok";

	auto scripted(ca::io::reactor& r) noexcept -> int {

		peer p{};
		ca::str heard{};
		auto client = client_type::make(r);
		if (!client || !p.open())
			return 41;
		auto over = [&](const record& got) noexcept { return until(r, [&] { return got.closed != 0U; }); };

		record first{};
		if (!client->start(p.endpoint, {}, &first) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !heard.starts_with("GET / HTTP/1.1\r\nhost: 127.0.0.1:") || !p.say(OK) || !over(first) || !fine(first) || client->connections() != 1U)
			return 42;
		if (!p.hang_up() || !until(r, [&] { return client->connections() == 0U; }))
			return 43;

		record kept{};
		if (!client->start(p.endpoint, {.authority = "example.org"}, &kept) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !heard.contains("\r\nhost: example.org\r\n") || !p.say(OK) || !over(kept))
			return 44;
		record stale{};
		if (!client->start(p.endpoint, {.target = "/again"}, &stale) || !p.hang_up() || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !heard.starts_with("GET /again ") || !p.say(OK) || !over(stale) || !fine(stale) || stale.opened != 1U || client->connections() != 1U)
			return 45;
		record late{};
		if (!client->start(p.endpoint, {.target = "/heard"}, &late) || !p.hear(r, heard, "\r\n\r\n") || !p.hang_up() || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !heard.starts_with("GET /heard ") || !p.say(OK) || !over(late) || !fine(late))
			return 46;
		record posted{};
		if (!client->start(p.endpoint, {.method = "POST", .body = "x"}, &posted) || !p.hear(r, heard, "x") || !p.hang_up() || !over(posted) || !broke(posted, ca::errc::connection_reset))
			return 47;
		record fresh{};
		if (!client->start(p.endpoint, {}, &fresh) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !p.hang_up() || !over(fresh) || !broke(fresh, ca::errc::connection_reset))
			return 48;

		for (const bool stray : {false, true}) {
			record before{};
			if (!client->start(p.endpoint, {}, &before) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !p.say(OK) || !over(before) || client->connections() != 1U)
				return 59;
			const int old = p.fd;
			if (stray ? !p.say("HTTP/1.1 500 No\r\nContent-Length: 0\r\n\r\n") : !p.hang_up())
				return 60;
			record after{};
			if (!client->start(p.endpoint, {.method = "POST", .body = "x"}, &after) || !p.accept(r) || !p.hear(r, heard, "x") || !p.say(OK) || !over(after) || !fine(after) || after.status != 200U || client->connections() != 1U)
				return 40;
			if (!p.hang_up() || !until(r, [&] { return client->connections() == 0U; }) || (stray && !ca::sys::close(old)))
				return 39;
		}

		record early{.upload = 100000000U};
		if (!client->start(p.endpoint, {.method = "POST", .streamed = true}, &early) || !p.accept(r) || !until(r, [&] { char buffer[64]; auto n = ca::sys::read(p.fd, buffer); return n && *n != 0U; })
			|| !p.say("HTTP/1.1 413 Content Too Large\r\nContent-Length: 0\r\n\r\n") || !over(early) || !fine(early) || early.status != 413U || client->connections() != 0U || !p.hang_up())
			return 49;
		record cut{};
		if (!client->start(p.endpoint, {}, &cut) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !p.say("HTTP/1.1 200 OK\r\nContent-Length: 10\r\n\r\nhalf") || !p.hang_up() || !over(cut) || !broke(cut, ca::errc::connection_reset) || cut.received != 4U)
			return 50;
		record open_ended{};
		if (!client->start(p.endpoint, {}, &open_ended) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !p.say("HTTP/1.1 200 OK\r\n\r\neverything") || !p.hang_up() || !over(open_ended) || !fine(open_ended) || open_ended.received != 10U || client->connections() != 0U)
			return 51;
		record wrong{};
		if (!client->start(p.endpoint, {}, &wrong) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !p.say("SSH-2.0-x\r\n\r\n") || !over(wrong) || !broke(wrong, ca::errc::protocol_error) || !p.hang_up())
			return 52;

		record reset{.holds = true};
		if (!client->start(p.endpoint, {}, &reset) || !p.accept(r))
			return 56;
		for (int i = 0; i < 5; ++i)
			if (!r.run_once(MILLISECOND))
				return 57;
		if (!p.say(OK) || !p.hang_up() || !until(r, [&] { return reset.held == 2U && r.watched() == 0U; }) || reset.closed != 0U || !reset.current->consume(2U) || !over(reset) || !fine(reset) || client->connections() != 0U)
			return 58;

		record drained{};
		if (!client->start(p.endpoint, {}, &drained) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n"))
			return 53;
		client->drain();
		if (!p.say(OK) || !r.run() || !fine(drained) || client->connections() != 0U || !p.hang_up())
			return 54;
		return client->cleanup() && heard.cleanup() && ca::sys::close(p.listener) ? 0 : 55;
	}

	auto timeouts(ca::io::reactor& r) noexcept -> int {

		peer p{};
		peer other{};
		ca::str heard{};
		auto client = client_type::make(r, {.max_connections = 1U, .write_timeout = 30 * MILLISECOND, .response_timeout = 30 * MILLISECOND, .body_timeout = 30 * MILLISECOND, .idle_timeout = 30 * MILLISECOND});
		if (!client || !p.open() || !other.open())
			return 61;
		auto over = [&](const record& got) noexcept { return until(r, [&] { return got.closed != 0U; }); };

		record silent{};
		if (!client->start(p.endpoint, {}, &silent) || !p.accept(r) || !over(silent) || !broke(silent, ca::errc::timed_out) || !p.hang_up())
			return 62;
		record stuck{};
		if (!client->start(p.endpoint, {}, &stuck) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !p.say("HTTP/1.1 200 OK\r\nContent-Length: 9\r\n\r\nabc") || !over(stuck) || !broke(stuck, ca::errc::timed_out) || stuck.received != 3U || !p.hang_up())
			return 63;
		record unread{.upload = 100000000U};
		if (!client->start(p.endpoint, {.method = "POST", .streamed = true}, &unread) || !p.accept(r) || !over(unread) || !broke(unread, ca::errc::timed_out) || !p.hang_up())
			return 64;
		record idle{};
		if (!client->start(p.endpoint, {}, &idle) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !p.say(OK) || !over(idle) || client->connections() != 1U || !until(r, [&] { return client->connections() == 0U; }) || !p.hang_up())
			return 65;
		record here{};
		record there{};
		if (!client->start(p.endpoint, {}, &here) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !p.say(OK) || !over(here) || client->connections() != 1U)
			return 66;
		if (!client->start(other.endpoint, {}, &there) || client->connections() != 1U || !other.accept(r) || !other.hear(r, heard, "\r\n\r\n") || !other.say(OK) || !over(there) || !fine(there) || !p.hang_up() || !other.hang_up())
			return 67;
		if (!client->cleanup())
			return 68;

		auto brief = client_type::make(r, {.total_timeout = 50 * MILLISECOND});
		if (!brief)
			return 69;
		record dripping{};
		if (!brief->start(p.endpoint, {}, &dripping) || !p.accept(r) || !p.hear(r, heard, "\r\n\r\n") || !p.say("HTTP/1.1 200 OK\r\n\r\n"))
			return 70;
		if (!until(r, [&] { return dripping.closed != 0U || !p.say("x"); }) || dripping.received == 0U)
			return 71;
		if (!broke(dripping, ca::errc::timed_out) || !p.hang_up() || !ca::sys::close(p.listener) || !ca::sys::close(other.listener))
			return 72;
		record refused{};
		if (auto started = brief->start(p.endpoint, {}, &refused); started ? !over(refused) || !broke(refused, ca::errc::connection_refused) : started.error() != ca::errc::connection_refused)
			return 73;
		return brief->cleanup() && heard.cleanup() ? 0 : 74;
	}

	struct stopper final : ca::io::task<stopper> {

		auto on_posted(ca::io::reactor& r) noexcept -> void {
			r.stop();
		}
	};

	auto serve(void* const reactor) noexcept -> void {
		(void)static_cast<ca::io::reactor*>(reactor)->run();
	}

	/* A server on a thread of its own, for the blocking call. */
	auto fetched(void) noexcept -> int {

		auto r = ca::io::reactor::make();
		if (!r)
			return 81;
		auto answer = [](ca::http::exchange& x, const ca::sv::str body) noexcept -> ca::result<void> {
			return x.path() == "/none" ? ca::result<void>{ca::http::refuse(404U)} : x.respond(200U, {{"content-type", "text/plain"}}, x.path() == "/echo" ? body : ca::sv::str{"pong"});
		};
		auto server = ca::http::make_simple(*r, ca::sys::ipv4_endpoint::loopback(0U), answer);
		if (!server)
			return 82;
		auto endpoint = server->endpoint();
		if (!endpoint || !server->start())
			return 83;
		auto thread = ca::sys::thread::make(&serve, &*r);
		if (!thread)
			return 91;
		int failed = 0;
		{
			auto pong = ca::http::fetch(*endpoint, {.target = "/ping"});
			if (!pong || pong->status() != 200U || pong->body() != "pong" || pong->field("Content-Type").value_or("") != "text/plain" || !pong->cleanup())
				failed = 84;
			auto echo = ca::http::fetch(*endpoint, {.method = "POST", .target = "/echo", .body = "body"});
			if (!echo || echo->body() != "body" || !echo->cleanup())
				failed = 85;
			auto none = ca::http::fetch(*endpoint, {.target = "/none"});
			if (!none || none->status() != 404U || !none->cleanup())
				failed = 86;
			auto over = ca::http::fetch(*endpoint, {}, {.limits = {.max_body = 3U}});
			if (over || over.error() != ca::errc::no_space)
				failed = 87;
			auto bad = ca::http::fetch(*endpoint, {.target = ""});
			if (bad || bad.error() != ca::errc::invalid_argument)
				failed = 88;
		}
		stopper last{};
		if (!r->post(last) || !thread->join())
			failed = 89;
		return failed != 0 ? failed : (server->cleanup() && r->cleanup() ? 0 : 90);
	}

} // namespace

auto main(void) -> int {

	if (const int failed = fetched(); failed != 0)
		return failed;
	auto reactor = ca::io::reactor::make();
	if (!reactor)
		return 100;
	if (const int failed = served(*reactor); failed != 0)
		return failed;
	if (const int failed = chained(*reactor); failed != 0)
		return failed;
	if (const int failed = scripted(*reactor); failed != 0)
		return failed;
	if (const int failed = timeouts(*reactor); failed != 0)
		return failed;
	return reactor->watched() == 0U && reactor->scheduled() == 0U && reactor->cleanup() ? 0 : 101;
}
