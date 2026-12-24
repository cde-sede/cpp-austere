// ca::http::h2_engine on an arbitrary connection, made of frames or raw: received whole or in pieces
// of any size, it reports the same requests, bodies, ends and failures; what it sends is always
// whole frames in an order HTTP/2 allows, within the windows it was given; a request it takes is
// clean; and a connection whose input ended finishes. With an output so tight that what is sent
// depends on when, the pieces are not compared. ASan and UBSan watch its buffers.
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/format/format_append.hpp"
#include "5-collections/http/h2_engine.hpp"
#include "5-collections/http/status_of.hpp"
#include "5-collections/string/str.hpp"
#include "fuzz/fuzz.hpp"
#include "tests/http/h2_peer.hpp"

namespace {

	using ca::http::event_kind;
	using ca::http::h2_engine;
	using http_test::h2_frame;
	using http_test::put;

	auto must(const bool condition, const char* const what) noexcept -> void {
		fuzz::require(condition, what);
	}

	/* Answers in the way bits and the exchange say: refused, whole, in pieces, of unknown length,
	   given up or never. */
	auto answer(h2_engine<>& engine, const ca::u64 id, const ca::u32 bits) noexcept -> void {

		static constexpr char BODY[700] = {};
		switch ((bits + id / 2U) % 6U) {
		case 0U:
			must(static_cast<bool>(engine.respond(id, 404U, {}, "")), "respond");
			return;
		case 1U: {
			const auto whole = engine.respond(id, 200U, {{"a", "b"}}, "whole");
			must(whole || whole.error() == ca::errc::no_space, "respond");
			return;
		}
		case 2U:
			must(engine.reset(id), "reset");
			return;
		case 3U:
			return;
		default: {
			const bool sized = (bits + id / 2U) % 6U == 4U;
			must(static_cast<bool>(engine.begin(id, 200U, {}, sized ? ca::optional<ca::u64>{sizeof(BODY)} : ca::optional<ca::u64>{})), "begin");
			const auto sent = engine.send(id, ca::sv::str{BODY, sizeof(BODY)});
			must(static_cast<bool>(sent), "send");
			if (!sized || *sent == sizeof(BODY))
				must(static_cast<bool>(engine.finish(id)), "finish");
		}
		}
	}

	auto play(ca::sv::str left, const ca::usz step, const ca::u32 bits, ca::str& log, http_test::h2_reader& peer) noexcept -> void {

		auto engine = h2_engine<>::make({.max_head = 256U, .max_fields = 6U, .max_body = 300U, .input_buffer = 64U, .output_buffer = (bits & 32U) != 0U ? 512U : 4096U, .max_streams = 4U, .stream_buffer = 64U});
		must(static_cast<bool>(engine), "make");
		bool ended = false;
		bool failed = false;
		for (ca::usz rounds = 0U; rounds < 1000000U; ++rounds) {
			auto event = engine->next_event();
			if (!event) {
				must(static_cast<bool>(ca::format_append(log, "refused {};", ca::http::status_of(event.error()))), "append");
				failed = true;
			}
			const bool reported = event && *event;
			if (reported) {
				const ca::http::event& e = **event;
				must(static_cast<bool>(ca::format_append(log, "{}:{}", e.stream(), static_cast<ca::u32>(e.kind()))), "append");
				if (e.kind() == event_kind::request) {
					const ca::http::request& r = e.request();
					must(!r.path().empty() && !r.path().contains(' ') && !r.path().contains('?') && !r.method().empty() && !r.authority().empty(), "a dirty request");
					must(static_cast<bool>(ca::format_append(log, "{} {}?{}@{}", r.method(), r.path(), r.query(), r.authority())), "append");
					for (const ca::http::field& f : r.fields()) {
						must(!f.name().empty() && !f.value().contains('\r') && !f.value().contains('\n') && !f.value().contains('\0'), "a dirty field");
						must(static_cast<bool>(ca::format_append(log, "|{}={}", f.name(), f.value())), "append");
					}
					if ((bits & 64U) != 0U)
						answer(*engine, e.stream(), bits);
				}
				if (e.kind() == event_kind::body) {
					put(log, ca::sv::str{reinterpret_cast<const char*>(e.body().data()), e.body().size()});
					if ((bits & 128U) == 0U)
						must(static_cast<bool>(engine->consume(e.stream(), e.body().size())), "consume");
				}
				if (e.kind() == event_kind::end && (bits & 64U) == 0U)
					answer(*engine, e.stream(), bits);
			}
			const ca::usz waiting = engine->output().size();
			must(peer.read(ca::sv::str{engine->output().data(), waiting}), "frames no client takes");
			engine->sent(waiting);
			if (failed) {
				must(engine->is_finished(), "a failed connection goes on");
				break;
			}
			if (reported)
				continue;
			const ca::usz taken = engine->receive(left.prefix(step));
			left = left.without_prefix(taken);
			must(taken != 0U || waiting != 0U || left.empty() || engine->is_finished(), "stuck with input left");
			if (ended && waiting == 0U)
				break;
			if (left.empty() && !ended) {
				engine->receive_end();
				ended = true;
			}
			if (engine->is_finished())
				break;
		}
		must(peer.held.empty(), "half a frame");
		must(static_cast<bool>(engine->cleanup()), "cleanup");
	}

	/* A connection made of what in says: mostly frames that hold together. */
	auto compose(fuzz::input& in, http_test::h2_writer& w) noexcept -> void {

		static const ca::http::field KNOWN[] = {{":method", "GET"}, {":scheme", "http"}, {":path", "/a?b"}, {":authority", "h"}, {":method", "HEAD"}, {"cookie", "a=b"}, {"content-length", "3"}, {"expect", "100-continue"}, {"te", "trailers"}, {"host", "h"}, {"connection", "x"}, {"x", ""}};
		w.hello();
		while (!in.empty() && w.text.size() < 60000U) {
			const ca::u32 kind = in.take<ca::u8>();
			const ca::u32 id = in.take<ca::u8>() % 16U;
			const ca::u32 flags = in.take<ca::u8>();
			char raw[80];
			ca::usz size = in.below(sizeof(raw));
			switch (kind % 10U) {
			case 0U:
			case 1U:
			case 2U: {
				ca::http::field list[8] = {KNOWN[0], KNOWN[1], KNOWN[2], KNOWN[3]};
				ca::usz count = 4U;
				for (; count < 4U + size % 4U; ++count)
					list[count] = KNOWN[in.below(sizeof(KNOWN) / sizeof(KNOWN[0]))];
				if (kind == 2U)
					list[in.below(4U)] = KNOWN[in.below(sizeof(KNOWN) / sizeof(KNOWN[0]))];
				(void)w.fields(id | 1U, (flags & 1U) | 4U, ca::borrowed_slice<const ca::http::field>{list, count});
				break;
			}
			case 3U:
			case 4U:
				for (ca::usz i = 0U; i < size; ++i)
					raw[i] = static_cast<char>('a' + i % 26U);
				(void)w.data(id | 1U, ca::sv::str{raw, size}, (flags & 1U) != 0U);
				break;
			case 5U:
				(void)w.window(id, flags * 16U);
				break;
			case 6U:
				(void)w.reset(id | 1U, 8U);
				break;
			case 7U:
				(void)w.setting(kind < 128U ? 4U : id, flags * 16U);
				break;
			default:
				for (ca::usz i = 0U; i < size; ++i)
					raw[i] = static_cast<char>(in.take<ca::u8>());
				(void)w.frame(static_cast<h2_frame>(kind / 10U % 11U), flags, id, ca::sv::str{raw, size});
				break;
			}
		}
	}

} // namespace

extern "C" auto LLVMFuzzerTestOneInput(const ca::u8* const data, const ca::usz size) -> int {

	fuzz::input in{data, size};
	const ca::u32 bits = in.take<ca::u8>();
	const ca::usz step = 1U + in.below(60U);
	http_test::h2_writer w{};
	if ((step & 1U) != 0U)
		compose(in, w);
	else {
		const ca::span<const ca::u8> rest = in.rest();
		w.hello();
		put(w.text, ca::sv::str{reinterpret_cast<const char*>(rest.data()), rest.size()});
	}

	ca::str logs[2]{};
	http_test::h2_reader peers[2]{};
	play(w.text, w.text.size() + 1U, bits, logs[0], peers[0]);
	play(w.text, step, bits, logs[1], peers[1]);
	const bool tight = (bits & 32U) != 0U;
	fuzz::require(tight || logs[0].view() == logs[1].view(), "events depend on how the input was split");
	fuzz::require(tight || peers[0].said.view() == peers[1].said.view() || peers[0].said.contains(":100") || peers[1].said.contains(":100"), "output depends on how the input was split");
	for (int i = 0; i < 2; ++i)
		fuzz::require(logs[i].cleanup() && peers[i].cleanup(), "cleanup");
	fuzz::require(static_cast<bool>(w.text.cleanup()), "cleanup");
	return 0;
}
