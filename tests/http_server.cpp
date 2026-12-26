// expect: exit 0
// link: both
// ca::http::server over loopback, clients and server on one thread: whole and streamed responses,
// bodies held back, answers found later by id, failures, pipelining, every timeout, a full table
// of connections, peers that leave, drain and cleanup; make_simple.
#include "1-primitives/config/platform.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/i64.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/read.hpp"
#include "3-system/file/write_all.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/io/poll.hpp"
#include "3-system/io/poll_events.hpp"
#include "3-system/net/ipv4_endpoint.hpp"
#include "3-system/net/shutdown.hpp"
#include "3-system/net/tcp_connect.hpp"
#include "3-system/time/clock.hpp"
#include "3-system/time/now.hpp"
#include "5-collections/http/refuse.hpp"
#include "5-collections/string/str.hpp"
#include "6-resources/io/reactor.hpp"
#include "7-services/http/exchange.hpp"
#include "7-services/http/make_simple.hpp"
#include "7-services/http/server.hpp"

namespace {

	constexpr ca::usz STREAMED = 3000000U;
	constexpr ca::i64 MILLISECOND = 1000000;
	constexpr ca::i64 PATIENCE = 5000 * MILLISECOND;

	struct state final {
		ca::u32 opened{0U};
		ca::u32 closed[6]{};
		ca::usz held{0U};
		ca::usz received{0U};
		ca::http::exchange* holder{nullptr};
		ca::http::exchange_id later{};
	};

	struct handler final {

		using context_type = state*;

		state* shared;
		ca::usz left{0U};

		explicit handler(state* const s) noexcept
		: shared{s} {
			++shared->opened;
		}

		auto on_request(ca::http::exchange& x) noexcept -> ca::result<void> {
			if (x.path() == "/hello")
				return x.respond(200U, {{"content-type", "text/plain"}}, x.query());
			if (x.path() == "/stream" || x.path() == "/endless") {
				left = x.path() == "/stream" ? STREAMED : ~ca::usz{0U};
				auto begun = x.begin(200U, {});
				return begun ? on_writable(x) : begun;
			}
			if (x.path() == "/late")
				shared->later = x.id();
			if (x.path() == "/hold")
				shared->holder = &x;
			if (x.path() == "/broken") {
				auto begun = x.begin(200U, {}, 10U);
				return begun ? ca::result<void>{ca::http::refuse(400U)} : begun;
			}
			if (x.path() == "/none")
				return ca::http::refuse(404U);
			if (x.path() == "/error")
				return ca::failure{ca::errc::no_entry};
			return {};
		}

		auto on_body(ca::http::exchange& x, const ca::span<const ca::byte> bytes) noexcept -> ca::result<void> {
			shared->received += bytes.size();
			if (x.path() != "/hold")
				return x.consume(bytes.size());
			shared->held += bytes.size();
			return {};
		}

		auto on_body_end(ca::http::exchange& x) noexcept -> ca::result<void> {
			return x.path() == "/count" || x.path() == "/hold" ? x.respond(200U, "counted") : ca::result<void>{};
		}

		auto on_writable(ca::http::exchange& x) noexcept -> ca::result<void> {
			static const ca::byte bytes[65536] = {};
			while (left != 0U) {
				const ca::usz size = left < sizeof(bytes) ? left : sizeof(bytes);
				auto sent = x.send(ca::span<const ca::byte>{bytes, size});
				if (!sent)
					return sent.propagate();
				left -= *sent;
				if (*sent != size)
					return {};
			}
			return x.finish();
		}

		auto on_close(const ca::http::exchange_end why) noexcept -> void {
			++shared->closed[static_cast<ca::usz>(why)];
		}
	};

	using server_type = ca::http::server<handler>;

	auto ends(const state& s, const ca::http::exchange_end why) noexcept -> ca::u32 {
		return s.closed[static_cast<ca::usz>(why)];
	}

	auto dial(const ca::sys::ipv4_endpoint endpoint) noexcept -> int {
		auto fd = ca::sys::tcp_connect(endpoint, ca::fs::cloexec_t::OPEN_VALUE);
		return fd ? *fd : -1;
	}

	auto say(const int fd, const ca::sv::str text) noexcept -> bool {
		return static_cast<bool>(ca::sys::write_all(fd, text));
	}

	/* Runs the reactor and appends what fd receives to got, until got ends with last, or, when last
	   is empty, until the peer closes. */
	auto hear(ca::io::reactor& r, const int fd, ca::str& got, const ca::sv::str last) noexcept -> bool {
		if (!got.resize(0U))
			return false;
		const ca::i64 deadline = ca::sys::now(ca::sys::clock::monotonic) + PATIENCE;
		while (ca::sys::now(ca::sys::clock::monotonic) < deadline) {
			if (!r.run_once(MILLISECOND))
				return false;
			ca::sys::poll_entry entry[1] = {ca::sys::poll_entry{fd, ca::sys::poll_events::readable}};
			if (auto ready = ca::sys::poll(entry, 0); !ready || *ready == 0U)
				continue;
			char buffer[65536];
			auto n = ca::sys::read(fd, buffer);
			if (!n || *n == 0U)
				return last.empty();
			if (!got.append(ca::sv::str{buffer, *n}))
				return false;
			if (!last.empty() && got.ends_with(last))
				return true;
		}
		return false;
	}

	template <typename F>
	auto until(ca::io::reactor& r, F&& reached) noexcept -> bool {
		const ca::i64 deadline = ca::sys::now(ca::sys::clock::monotonic) + PATIENCE;
		while (!reached())
			if (!r.run_once(MILLISECOND) || ca::sys::now(ca::sys::clock::monotonic) > deadline)
				return false;
		return true;
	}

	auto exchanges(ca::io::reactor& r) noexcept -> int {

		using ca::http::exchange_end;
		state s{};
		auto made = server_type::make(r, ca::sys::ipv4_endpoint::loopback(0U), &s, {.limits = {.max_body = 1U << 20U}});
		if (!made || !made->start())
			return 1;
		auto endpoint = made->endpoint();
		if (!endpoint)
			return 2;
		ca::str got{};
		const int fd = dial(*endpoint);
		if (!say(fd, "GET /hello?you HTTP/1.1\r\nHost: h\r\n\r\n") || !hear(r, fd, got, "\r\n\r\nyou") || !got.starts_with("HTTP/1.1 200 OK\r\ncontent-type: text/plain\r\ndate: ") || !got.contains(" GMT\r\ncontent-length: 3\r\n"))
			return 3;
		if (!say(fd, "GET /hello?1 HTTP/1.1\r\nHost: h\r\n\r\nPOST /count HTTP/1.1\r\nHost: h\r\nContent-Length: 3\r\n\r\nabcGET /hello?3 HTTP/1.1\r\nHost: h\r\n\r\n") || !hear(r, fd, got, "\r\n\r\n3") || got.count("HTTP/1.1 200 OK\r\n") != 3U || !got.contains("counted") || s.received != 3U)
			return 4;

		if (!say(fd, "GET /stream HTTP/1.1\r\nHost: h\r\n\r\n") || !hear(r, fd, got, "\r\n0\r\n\r\n") || got.size() < STREAMED || got.count('\0') != STREAMED)
			return 5;
		if (!say(fd, "GET /none HTTP/1.1\r\nHost: h\r\n\r\nGET /error HTTP/1.1\r\nHost: h\r\n\r\nGET /hello?z HTTP/1.1\r\nHost: h\r\n\r\n") || !hear(r, fd, got, "\r\n\r\nz") || !got.contains("HTTP/1.1 404 Not Found\r\n") || !got.contains("HTTP/1.1 500 Internal Server Error\r\n"))
			return 6;

		if (!say(fd, "GET /late HTTP/1.1\r\nHost: h\r\n\r\n") || !until(r, [&] { return s.later != ca::http::exchange_id{}; }))
			return 7;
		{
			auto x = made->find(s.later);
			if (!x || !x->respond(200U, "at last") || !hear(r, fd, got, "at last") || made->find(s.later).has_value())
				return 8;
		}

		s.received = 0U;
		if (!say(fd, "POST /hold HTTP/1.1\r\nHost: h\r\nContent-Length: 100000\r\n\r\n") || !until(r, [&] { return s.holder != nullptr; }))
			return 9;
		{
			ca::str body{};
			if (!body.resize(100000U, 'b') || !say(fd, body))
				return 10;
			for (int i = 0; i < 20; ++i)
				if (!r.run_once(MILLISECOND))
					return 11;
			if (s.received == 0U || s.received > 16384U + 16384U)
				return 12;
			while (s.received != 100000U) {
				const ca::usz before = s.received;
				if (!s.holder->consume(s.held))
					return 13;
				s.held = 0U;
				if (!until(r, [&] { return s.received != before; }))
					return 14;
			}
			if (!body.cleanup() || !hear(r, fd, got, "counted"))
				return 15;
		}
		if (ends(s, exchange_end::completed) != s.opened || made->connections() != 1U)
			return 16;

		if (!say(fd, "GET /broken HTTP/1.1\r\nHost: h\r\n\r\n") || !hear(r, fd, got, "") || ends(s, exchange_end::aborted) != 1U || !ca::sys::close(fd))
			return 17;

		const int bad = dial(*endpoint);
		if (!say(bad, "GET / HTTP/1.1\r\n\r\n") || !hear(r, bad, got, "") || !got.starts_with("HTTP/1.1 400 Bad Request\r\n") || !ca::sys::close(bad))
			return 18;
		const int half = dial(*endpoint);
		if (!say(half, "GET /hello?half HTTP/1.1\r\nHost: h\r\n\r\n") || !ca::sys::shutdown(half, ca::sys::shutdown_side::write) || !hear(r, half, got, "") || !got.ends_with("half") || !ca::sys::close(half))
			return 19;
		const int rude = dial(*endpoint);
		if (!say(rude, "GET /endless HTTP/1.1\r\nHost: h\r\n\r\n") || !until(r, [&] { return made->connections() == 1U; }) || !ca::sys::close(rude) || !until(r, [&] { return made->connections() == 0U; }) || ends(s, exchange_end::peer_closed) != 1U)
			return 20;

		const int waiting = dial(*endpoint);
		const int idle = dial(*endpoint);
		s.later = {};
		if (!say(waiting, "GET /late HTTP/1.1\r\nHost: h\r\n\r\n") || !until(r, [&] { return s.later != ca::http::exchange_id{} && made->connections() == 2U; }) || !made->drain() || !hear(r, idle, got, "") || !got.empty())
			return 21;
		auto x = made->find(s.later);
		if (!x || !x->respond(200U, "bye") || !hear(r, waiting, got, "") || !got.ends_with("connection: close\r\n\r\nbye"))
			return 22;
		if (!ca::sys::close(waiting) || !ca::sys::close(idle) || !until(r, [&] { return made->connections() == 0U; }))
			return 23;
		return made->cleanup() && got.cleanup() && r.watched() == 0U && r.scheduled() == 0U ? 0 : 24;
	}

	auto limits(ca::io::reactor& r) noexcept -> int {

		using ca::http::exchange_end;
		state s{};
		auto made = server_type::make(r, ca::sys::ipv4_endpoint::loopback(0U), &s, {.limits = {.output_buffer = 512U}, .max_connections = 2U, .idle_timeout = 30 * MILLISECOND, .head_timeout = 60 * MILLISECOND, .body_timeout = 30 * MILLISECOND, .write_timeout = 60 * MILLISECOND, .linger_timeout = 30 * MILLISECOND});
		if (!made || !made->start())
			return 31;
		auto endpoint = made->endpoint();
		if (!endpoint)
			return 32;
		ca::str got{};
		const int idle = dial(*endpoint);
		if (!hear(r, idle, got, "") || !got.empty() || !ca::sys::close(idle))
			return 33;
		const int slow = dial(*endpoint);
		if (!say(slow, "GET / HT") || !hear(r, slow, got, "") || !got.starts_with("HTTP/1.1 408 Request Timeout\r\n") || !ca::sys::close(slow))
			return 34;
		const int stuck = dial(*endpoint);
		if (!say(stuck, "POST /count HTTP/1.1\r\nHost: h\r\nContent-Length: 9\r\n\r\nabc") || !hear(r, stuck, got, "") || !got.starts_with("HTTP/1.1 408 ") || !ca::sys::close(stuck) || ends(s, exchange_end::timed_out) != 1U)
			return 35;
		const int deaf = dial(*endpoint);
		if (!say(deaf, "GET /endless HTTP/1.1\r\nHost: h\r\n\r\n") || !until(r, [&] { return ends(s, exchange_end::timed_out) == 2U; }) || !ca::sys::close(deaf))
			return 36;

		s.later = {};
		const int first = dial(*endpoint);
		const int second = dial(*endpoint);
		const int third = dial(*endpoint);
		if (!say(first, "GET /late HTTP/1.1\r\nHost: h\r\n\r\n") || !say(second, "GET /late HTTP/1.1\r\nHost: h\r\n\r\n") || !say(third, "GET /hello?3 HTTP/1.1\r\nHost: h\r\n\r\n"))
			return 37;
		const ca::u32 opened = s.opened;
		for (int i = 0; i < 20; ++i)
			if (!r.run_once(MILLISECOND))
				return 38;
		if (made->connections() != 2U || s.opened != opened + 2U)
			return 39;
		auto last = made->find(s.later);
		if (!last)
			return 43;
		last->abort();
		if (!hear(r, third, got, "\r\n\r\n3") || ends(s, exchange_end::aborted) != 1U)
			return 40;
		if (!ca::sys::close(first) || !ca::sys::close(second) || !ca::sys::close(third) || !made->cleanup() || ends(s, exchange_end::stopped) != 1U)
			return 41;
		return got.cleanup() && r.watched() == 0U && r.scheduled() == 0U ? 0 : 42;
	}

	auto simple(ca::io::reactor& r) noexcept -> int {

		ca::u32 calls = 0U;
		auto answer = [&calls](ca::http::exchange& x, const ca::sv::str body) noexcept -> ca::result<void> {
			++calls;
			return x.path() == "/echo" ? x.respond(200U, body) : ca::result<void>{};
		};
		auto made = ca::http::make_simple(r, ca::sys::ipv4_endpoint::loopback(0U), answer);
		if (!made || !made->start())
			return 51;
		auto endpoint = made->endpoint();
		ca::str got{};
		ca::str body{};
		if (!endpoint || !body.resize(300000U, 'e') || !body.append("end"))
			return 52;
		const int fd = dial(*endpoint);
		if (!say(fd, "POST /echo HTTP/1.1\r\nHost: h\r\nTransfer-Encoding: chunked\r\n\r\n5\r\nhello\r\n1\r\n!\r\n0\r\n\r\n") || !hear(r, fd, got, "\r\n\r\nhello!"))
			return 53;
		if (!say(fd, "POST /echo HTTP/1.1\r\nHost: h\r\nContent-Length: 300003\r\n\r\n"))
			return 54;
		for (ca::usz at = 0U; at < body.size(); at += 10000U)
			if (!say(fd, body.slice(at, 10000U)) || !r.run_once(0))
				return 55;
		if (!hear(r, fd, got, "end") || !got.ends_with(body))
			return 56;
		if (!say(fd, "GET /forgotten HTTP/1.1\r\nHost: h\r\n\r\n") || !hear(r, fd, got, "content-length: 0\r\n\r\n") || !got.starts_with("HTTP/1.1 500 ") || calls != 3U)
			return 57;
		return ca::sys::close(fd) && made->cleanup() && got.cleanup() && body.cleanup() ? 0 : 58;
	}

	auto ports(ca::io::reactor& r) noexcept -> int {

		state s{};
		auto first = server_type::make(r, ca::sys::ipv4_endpoint::loopback(0U), &s, {.reuse_port = true});
		if (ca_platform(windows))
			return !first && first.error() == ca::errc::not_supported ? 0 : 66;
		if (!first || !first->start())
			return 61;
		auto endpoint = first->endpoint();
		if (!endpoint)
			return 62;
		auto second = server_type::make(r, *endpoint, &s, {.reuse_port = true});
		auto third = server_type::make(r, *endpoint, &s);
		if (!second || !second->start() || third || third.error() != ca::errc::address_in_use)
			return 63;
		if (server_type::make(r, *endpoint, &s, {.limits = {.max_head = 1U}}).ok())
			return 64;
		return second->cleanup() && second->cleanup() && first->cleanup() && s.opened == 0U ? 0 : 65;
	}

} // namespace

auto main(void) -> int {

	auto r = ca::io::reactor::make();
	if (!r)
		return 100;
	if (const int failed = exchanges(*r); failed != 0)
		return failed;
	if (const int failed = limits(*r); failed != 0)
		return failed;
	if (const int failed = simple(*r); failed != 0)
		return failed;
	if (const int failed = ports(*r); failed != 0)
		return failed;
	return r->cleanup() ? 0 : 101;
}
