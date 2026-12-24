// expect: exit 0
// link: both
// ca::http::server over HTTP/2 in the clear, clients and server on one thread: many exchanges on one
// connection answered in any order, a response larger than every window, uploads held back, ends
// and failures that cost only their own exchange, timeouts, drain, cleanup; http2 turned off.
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
#include "3-system/net/ipv4_endpoint.hpp"
#include "3-system/net/tcp_connect.hpp"
#include "5-collections/http/refuse.hpp"
#include "5-collections/http/version.hpp"
#include "6-resources/io/reactor.hpp"
#include "7-services/http/exchange.hpp"
#include "7-services/http/server.hpp"
#include "http/h2_peer.hpp"

namespace {

	using ca::http::exchange_end;
	using http_test::h2_reader;
	using http_test::h2_writer;

	constexpr ca::usz STREAMED = 3000000U;
	constexpr ca::i64 MILLISECOND = 1000000;
	constexpr ca::u32 ROUNDS = 5000U;

	struct state final {
		ca::u32 opened{0U};
		ca::u32 closed[6]{};
		ca::usz received{0U};
		ca::usz held{0U};
		ca::http::exchange* holder{nullptr};
		ca::http::exchange_id late[2]{};
		ca::u32 lates{0U};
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
			if (x.request().version() != ca::http::version::http_2)
				return ca::http::refuse(505U);
			if (x.path() == "/hello")
				return x.respond(200U, x.query());
			if (x.path() == "/stream") {
				left = STREAMED;
				auto begun = x.begin(200U, {});
				return begun ? on_writable(x) : begun;
			}
			if (x.path() == "/large") {
				static constexpr char BYTES[200000] = {};
				return x.respond(200U, ca::sv::str{BYTES, sizeof(BYTES)});
			}
			if (x.path() == "/late")
				shared->late[shared->lates++] = x.id();
			if (x.path() == "/hold")
				shared->holder = &x;
			if (x.path() == "/abort")
				x.abort();
			if (x.path() == "/broken") {
				auto begun = x.begin(200U, {}, 10U);
				return begun ? ca::result<void>{ca::http::refuse(400U)} : begun;
			}
			return x.path() == "/none" ? ca::result<void>{ca::http::refuse(404U)} : ca::result<void>{};
		}

		auto on_body(ca::http::exchange& x, const ca::span<const ca::byte> bytes) noexcept -> ca::result<void> {
			shared->received += bytes.size();
			if (x.path() != "/hold")
				return x.consume(bytes.size());
			shared->held += bytes.size();
			return {};
		}

		auto on_body_end(ca::http::exchange& x) noexcept -> ca::result<void> {
			return x.path() == "/hold" ? x.respond(200U, "held") : ca::result<void>{};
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

		auto on_close(const exchange_end why) noexcept -> void {
			++shared->closed[static_cast<ca::usz>(why)];
		}
	};

	using server_type = ca::http::server<handler>;

	/* A client and the reactor its server runs on. */
	struct client final {

		ca::io::reactor& reactor;
		int fd;
		h2_writer out{};
		h2_reader in{};
		bool closed{false};

		/* Sends what was written and lets the server run once; what it answers goes to in. */
		auto turn(void) noexcept -> bool {
			if (!out.text.empty() && !ca::sys::write_all(fd, out.text))
				return false;
			out.text.clear();
			if (!reactor.run_once(MILLISECOND))
				return false;
			static char buffer[65536];
			for (;;) {
				auto got = ca::sys::read(fd, buffer);
				if (!got)
					return got.error() == ca::errc::try_again;
				closed = *got == 0U;
				if (closed)
					return true;
				if (!in.read(ca::sv::str{buffer, *got}))
					return false;
			}
		}

		template <typename F>
		auto until(F&& reached) noexcept -> bool {
			for (ca::u32 i = 0U; i < ROUNDS; ++i) {
				if (reached())
					return true;
				if (!turn())
					return false;
			}
			return false;
		}

		auto hears(const ca::sv::str what) noexcept -> bool {
			return until([&] { return in.said.contains(what); });
		}

		auto cleanup(void) noexcept -> bool {
			return ca::sys::close(fd) && out.text.cleanup() && in.cleanup();
		}
	};

	auto dial(ca::io::reactor& r, const server_type& server) noexcept -> client {
		auto endpoint = server.endpoint();
		if (!endpoint)
			ca::trap("no endpoint");
		auto fd = ca::sys::tcp_connect(*endpoint, ca::fs::cloexec_t::OPEN_VALUE | ca::fs::nonblock_t::OPEN_VALUE);
		if (!fd)
			ca::trap("no connection");
		return client{r, *fd};
	}

	auto ends(const state& s, const exchange_end why) noexcept -> ca::u32 {
		return s.closed[static_cast<ca::usz>(why)];
	}

	auto exchanges(ca::io::reactor& r) noexcept -> int {

		state s{};
		auto made = server_type::make(r, ca::sys::ipv4_endpoint::loopback(0U), &s);
		if (!made || !made->start())
			return 1;
		client c = dial(r, *made);
		http_test::put(c.out.text, "PRI * HTTP");
		if (!c.turn() || !c.turn() || !c.in.said.empty())
			return 2;
		c.out.text.clear();
		h2_writer greeting{};
		greeting.hello();
		http_test::put(c.out.text, greeting.text.view().without_prefix(10U));
		c.out.request(1U, "GET", "/hello?you", true);
		if (!greeting.text.cleanup() || !c.hears("1:200 content-length=3 1+3. ") || !c.in.said.starts_with("S 0^983041 s "))
			return 3;

		c.out.request(3U, "GET", "/late", true).request(5U, "GET", "/late", true).request(7U, "GET", "/hello?z", true);
		if (!c.hears("7+1. ") || s.lates != 2U)
			return 4;
		{
			auto second = made->find(s.late[1]);
			if (!second || !second->respond(200U, "second") || !c.hears("5+6. ") || made->find(s.late[1]).has_value())
				return 5;
			auto first = made->find(s.late[0]);
			if (!first || !first->respond(200U, "first") || !c.hears("3+5. "))
				return 6;
		}

		c.in.bytes = 0U;
		c.out.request(9U, "GET", "/stream", true).request(11U, "GET", "/none", true).request(13U, "GET", "/abort", true).request(15U, "GET", "/broken", true);
		if (!c.hears("11:404 ") || !c.hears("13!2 ") || !c.hears("15!2 "))
			return 7;
		ca::usz granted = 65535U - 15U;
		if (!c.until([&] {
			if (c.in.bytes == granted && granted < STREAMED) {
				c.out.window(0U, 50000U).window(9U, 50000U);
				granted += 50000U;
			}
			return c.in.bytes >= STREAMED;
		}) || !c.hears("9+0. ") || c.in.bytes != STREAMED)
			return 8;

		c.in.bytes = 0U;
		c.out.window(0U, 1000000U).request(17U, "GET", "/large", true).request(19U, "GET", "/hello?w", true);
		if (!c.hears("19+1. ") || c.in.bytes > 65536U)
			return 9;
		c.out.window(17U, 500000U);
		if (!c.until([&] { return c.in.bytes == 200001U; }))
			return 10;

		s.received = 0U;
		static constexpr char BODY[16384] = {};
		c.out.request(21U, "POST", "/hold", false);
		for (int i = 0; i < 4; ++i)
			c.out.data(21U, ca::sv::str{BODY, sizeof(BODY)}, false);
		if (!c.until([&] { return s.received == 65536U; }) || c.in.said.contains("21^"))
			return 11;
		c.out.request(23U, "GET", "/hello?meanwhile", true);
		if (!c.hears("23+9. ") || !s.holder->consume(s.held) || !c.hears("21^65536 "))
			return 12;
		c.out.data(21U, "end", true);
		if (!c.hears("21+4. "))
			return 13;

		s.lates = 0U;
		c.out.request(25U, "GET", "/late", true).request(27U, "POST", "/count", false);
		if (!c.until([&] { return s.lates == 1U && s.opened == 14U; }))
			return 14;
		c.out.reset(27U, 8U);
		if (!c.until([&] { return ends(s, exchange_end::peer_closed) == 1U; }) || ends(s, exchange_end::aborted) != 2U || !made->drain() || !c.hears("G0/27 "))
			return 15;
		auto last = made->find(s.late[0]);
		if (!last || !last->respond(200U, "bye") || !c.hears("25+3. ") || !c.until([&] { return c.closed; }) || !c.cleanup())
			return 16;
		for (int i = 0; i < 20 && made->connections() != 0U; ++i)
			if (!r.run_once(MILLISECOND))
				return 17;
		return made->cleanup() && r.watched() == 0U && r.scheduled() == 0U && ends(s, exchange_end::completed) == 11U ? 0 : 18;
	}

	auto ending(ca::io::reactor& r) noexcept -> int {

		state s{};
		auto made = server_type::make(r, ca::sys::ipv4_endpoint::loopback(0U), &s, {.idle_timeout = 60 * MILLISECOND, .head_timeout = 60 * MILLISECOND, .body_timeout = 40 * MILLISECOND, .write_timeout = 60 * MILLISECOND, .linger_timeout = 30 * MILLISECOND});
		if (!made || !made->start())
			return 21;

		client slow = dial(r, *made);
		slow.out.hello().request(1U, "POST", "/count", false).data(1U, "part", false).request(3U, "GET", "/late", true);
		if (!slow.hears("1:408. 1!0 ") || ends(s, exchange_end::timed_out) != 1U)
			return 22;
		auto x = made->find(s.late[0]);
		if (!x || !x->respond(200U, "still") || !slow.hears("3+5. ") || !slow.until([&] { return slow.closed; }) || !slow.cleanup())
			return 23;

		client deaf = dial(r, *made);
		deaf.out.hello().request(1U, "GET", "/stream", true);
		if (!deaf.until([&] { return deaf.closed; }) || deaf.in.bytes != 65535U || ends(s, exchange_end::timed_out) != 2U || !deaf.cleanup())
			return 24;

		client half = dial(r, *made);
		half.out.hello();
		half.out.number(5U, 3U);
		if (!half.until([&] { return half.closed; }) || !half.in.said.contains("G0/0 ") || !half.cleanup())
			return 25;

		client wrong = dial(r, *made);
		s.lates = 0U;
		wrong.out.hello().request(1U, "GET", "/late", true).data(9U, "", true);
		if (!wrong.until([&] { return wrong.closed; }) || !wrong.in.said.contains("G1/1 ") || ends(s, exchange_end::refused) != 1U || !wrong.cleanup())
			return 26;

		client gone = dial(r, *made);
		s.lates = 0U;
		gone.out.hello().request(1U, "GET", "/late", true).request(3U, "POST", "/hold", false);
		if (!gone.until([&] { return s.opened == 6U; }) || !gone.cleanup())
			return 27;
		for (int i = 0; i < 100 && ends(s, exchange_end::peer_closed) != 1U; ++i)
			if (!r.run_once(MILLISECOND))
				return 28;
		if (ends(s, exchange_end::peer_closed) != 1U || made->connections() != 1U)
			return 31;

		client left = dial(r, *made);
		s.lates = 0U;
		left.out.hello().request(1U, "GET", "/late", true).request(3U, "GET", "/late", true);
		if (!left.until([&] { return s.lates == 2U; }) || !made->cleanup() || ends(s, exchange_end::stopped) != 3U || !left.cleanup())
			return 29;
		return r.watched() == 0U && r.scheduled() == 0U ? 0 : 30;
	}

	auto turned_off(ca::io::reactor& r) noexcept -> int {

		state s{};
		auto made = server_type::make(r, ca::sys::ipv4_endpoint::loopback(0U), &s, {.http2 = false});
		if (!made || !made->start())
			return 41;
		client c = dial(r, *made);
		c.out.hello();
		if (!ca::sys::write_all(c.fd, c.out.text))
			return 42;
		char answer[256];
		for (int i = 0; i < 100; ++i) {
			if (!r.run_once(MILLISECOND))
				return 43;
			auto got = ca::sys::read(c.fd, answer);
			if (got)
				return *got > 8U && ca::sv::str{answer, 7U} == "HTTP/1." && made->cleanup() && c.cleanup() ? 0 : 44;
			if (got.error() != ca::errc::try_again)
				return 45;
		}
		return 46;
	}

} // namespace

auto main(void) -> int {

	auto r = ca::io::reactor::make();
	if (!r)
		return 100;
	if (const int failed = exchanges(*r); failed != 0)
		return failed;
	if (const int failed = ending(*r); failed != 0)
		return failed;
	if (const int failed = turned_off(*r); failed != 0)
		return failed;
	return r->cleanup() ? 0 : 101;
}
