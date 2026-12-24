// ca::http::h1_engine on an arbitrary connection: received whole or in pieces of any size, it
// reports the same requests, bodies and refusals and writes the same bytes; every view it gives is
// inside what was received; a request it takes has a clean path and field values; and a connection
// whose input ended finishes. ASan and UBSan watch its buffers.
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/format/format_append.hpp"
#include "5-collections/http/h1_engine.hpp"
#include "5-collections/http/status_of.hpp"
#include "5-collections/string/str.hpp"
#include "fuzz/fuzz.hpp"

namespace {

	auto add(ca::str& log, const ca::sv::str text) noexcept -> void {
		fuzz::require(static_cast<bool>(log.append(text)), "append");
	}

	/* out without its 100 Continue: one is sent only when the body had not come yet, which depends on
	   the split. */
	auto without_interims(ca::sv::str out, ca::str& to) noexcept -> void {

		constexpr ca::sv::str INTERIM = "HTTP/1.1 100 Continue\r\n\r\n";
		while (!out.empty()) {
			if (out.starts_with(INTERIM)) {
				out = out.without_prefix(INTERIM.size());
				continue;
			}
			add(to, out.prefix(1U));
			out = out.without_prefix(1U);
		}
	}

	/* Answers in the way bits says: refused, whole, in pieces or of unknown length. */
	auto answer(ca::http::h1_engine<>& engine, const ca::http::event& e, const ca::u8 bits) noexcept -> void {

		if ((bits & 3U) == 0U) {
			fuzz::require(static_cast<bool>(engine.respond(e.stream(), 404U, {}, "")), "respond");
			return;
		}
		if ((bits & 3U) == 1U) {
			fuzz::require(static_cast<bool>(engine.respond(e.stream(), 200U, {{"a", "b"}}, "whole")), "respond");
			return;
		}
		fuzz::require(static_cast<bool>(engine.begin(e.stream(), 200U, {}, (bits & 3U) == 2U ? ca::optional<ca::u64>{6U} : ca::optional<ca::u64>{})), "begin");
		for (int i = 0; i < 2; ++i) {
			auto sent = engine.send(e.stream(), ca::sv::str{"abc"});
			fuzz::require(sent && *sent == 3U, "send");
		}
		fuzz::require(static_cast<bool>(engine.finish(e.stream())), "finish");
	}

	auto play(ca::sv::str left, const ca::usz step, const ca::u8 bits, ca::str& log, ca::str& out) noexcept -> void {

		auto engine = ca::http::h1_engine<>::make({.max_head = 128U, .max_fields = 4U, .max_body = 300U, .input_buffer = 64U, .output_buffer = 512U});
		fuzz::require(static_cast<bool>(engine), "make");
		bool ended = false;
		ca::usz rounds = 0U;
		while (!engine->is_finished()) {
			fuzz::require(++rounds < 100000U, "a connection that never ends");
			auto event = engine->next_event();
			if (!event)
				fuzz::require(static_cast<bool>(ca::format_append(log, "refused {};", ca::http::status_of(event.error()))), "append");
			else if (*event) {
				const ca::http::event& e = **event;
				if (e.kind() == ca::http::event_kind::request) {
					fuzz::require(!e.request().path().empty() && !e.request().path().contains(' ') && !e.request().path().contains('?'), "a dirty path");
					add(log, e.request().method());
					add(log, " ");
					add(log, e.request().path());
					add(log, "?");
					add(log, e.request().query());
					add(log, "@");
					add(log, e.request().authority());
					for (const ca::http::field& f : e.request().fields()) {
						fuzz::require(!f.name().empty() && !f.value().contains('\r') && !f.value().contains('\n') && !f.value().contains('\0'), "a dirty field");
						add(log, "|");
						add(log, f.name());
						add(log, "=");
						add(log, f.value());
					}
					add(log, ":");
					if ((bits & 4U) != 0U)
						answer(*engine, e, bits);
				}
				if (e.kind() == ca::http::event_kind::body) {
					add(log, ca::sv::str{reinterpret_cast<const char*>(e.body().data()), e.body().size()});
					fuzz::require(static_cast<bool>(engine->consume(e.stream(), e.body().size())), "consume");
				}
				if (e.kind() == ca::http::event_kind::end) {
					add(log, ";");
					answer(*engine, e, bits);
				}
				continue;
			}
			const ca::usz waiting = engine->output().size();
			add(out, ca::sv::str{engine->output().data(), waiting});
			engine->sent(waiting);
			const ca::usz taken = engine->receive(left.prefix(step));
			left = left.without_prefix(taken);
			fuzz::require(taken != 0U || waiting != 0U || left.empty() || engine->is_finished(), "stuck with input left");
			if (left.empty() && !ended) {
				engine->receive_end();
				ended = true;
			}
		}
		fuzz::require(static_cast<bool>(engine->cleanup()), "cleanup");
	}

} // namespace

extern "C" auto LLVMFuzzerTestOneInput(const ca::u8* const data, const ca::usz size) -> int {

	fuzz::input in{data, size};
	const ca::u8 bits = in.take<ca::u8>();
	const ca::usz step = 1U + in.below(40U);
	const ca::span<const ca::u8> rest = in.rest();
	const ca::sv::str input{reinterpret_cast<const char*>(rest.data()), rest.size()};

	ca::str logs[2]{};
	ca::str outs[2]{};
	play(input, input.size() + 1U, bits, logs[0], outs[0]);
	play(input, step, bits, logs[1], outs[1]);
	fuzz::require(logs[0].view() == logs[1].view(), "events depend on how the input was split");
	ca::str finals[2]{};
	for (int i = 0; i < 2; ++i)
		without_interims(outs[i], finals[i]);
	fuzz::require(finals[0].view() == finals[1].view() || (bits & 4U) != 0U, "output depends on how the input was split");
	for (int i = 0; i < 2; ++i)
		fuzz::require(logs[i].cleanup() && outs[i].cleanup() && finals[i].cleanup(), "cleanup");
	return 0;
}
