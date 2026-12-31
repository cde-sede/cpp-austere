// expect: exit 0
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/error/errc.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "5-collections/compress/deflate.hpp"
#include "5-collections/compress/inflate.hpp"
#include "5-collections/compress/wrapper.hpp"

using ca::compress::wrapper;

static int live_blocks = 0;
static int allowed = 1000000;

struct counting final {
	auto allocate(const ca::usz size, const ca::usz alignment) const noexcept -> ca::result<ca::allocation> {
		if (allowed == 0)
			return ca::failure{ca::errc::out_of_memory};
		--allowed;
		++live_blocks;
		return ca::heap{}.allocate(size, alignment);
	}
	auto deallocate(const ca::allocation block, const ca::usz alignment) const noexcept -> void {
		--live_blocks;
		ca::heap{}.deallocate(block, alignment);
	}
};

static ca::byte source[400000];

static auto fill(const ca::usz size, const int pattern) noexcept -> void {

	ca::u32 state = static_cast<ca::u32>(size) * 7U + static_cast<ca::u32>(pattern);
	const ca::sv::str words{"the quick brown fox jumps over the lazy dog and runs away "};
	for (ca::usz i = 0U; i < size; ++i) {
		    state = state * 1664525U + 1013904223U;
		source[i] = pattern == 0 ? static_cast<ca::byte>(state >> 24U) : pattern == 1 ? static_cast<ca::byte>(words[i % words.size()])
			: pattern == 2 ? ca::byte{0U} : pattern == 3 ? static_cast<ca::byte>('a' + (state >> 30U)) : pattern == 4 ? static_cast<ca::byte>((i * i) >> 3U)
			: static_cast<ca::byte>(words[(i + (state >> 29U)) % words.size()]);
	}
}

// Compresses the first size bytes of source and gets them back; the compressed size, or 0.
[[nodiscard]] static auto round_trip(const ca::usz size, const wrapper kind) noexcept -> ca::usz {

	const ca::span<const ca::byte> data{source, size};
	auto packed = ca::compress::deflate(counting{}, data, kind);
	if (!packed)
		return 0U;
	auto again = ca::compress::deflate(counting{}, data, kind);
	bool same = again && again->size() == packed->size();
	for (ca::usz i = 0U; same && i < packed->size(); ++i)
		same = (*again)[i] == (*packed)[i];
	auto back = ca::compress::inflate(counting{}, *packed, kind, size);
	same = same && back && back->size() == size;
	for (ca::usz i = 0U; same && i < size; ++i)
		same = (*back)[i] == source[i];
	const ca::usz length = packed->size();
	if (!packed->cleanup() || !again || !again->cleanup() || !back || !back->cleanup() || live_blocks != 0)
		return 0U;
	return same ? length : 0U;
}

auto main(void) -> int {
	for (int pattern = 0; pattern < 6; ++pattern)
		for (const ca::usz size : {ca::usz{0U}, ca::usz{1U}, ca::usz{2U}, ca::usz{3U}, ca::usz{4U}, ca::usz{100U}, ca::usz{258U}, ca::usz{259U},
			ca::usz{32768U}, ca::usz{32769U}, ca::usz{65535U}, ca::usz{65536U}, ca::usz{70000U}, ca::usz{400000U}}) {
			fill(size, pattern);
			for (const wrapper kind : {wrapper::none, wrapper::zlib, wrapper::gzip}) {
				const ca::usz length = round_trip(size, kind);
				const ca::usz framing = kind == wrapper::gzip ? 18U : kind == wrapper::zlib ? 6U : 0U;
				if (length == 0U)
					return 1 + pattern;
				if (length > size + framing + 5U * (size / 32768U + 1U))
					return 10 + pattern;
				if (pattern >= 1 && pattern <= 3 && size >= 32768U && length > size / 3U)
					return 20 + pattern;
				if (pattern == 2 && size == 400000U && length > 500U + framing)
					return 30;
			}
		}

	fill(1000U, 1);
	auto gzip = ca::compress::deflate(ca::span<const ca::byte>{source, 1000U});
	auto zlib = ca::compress::deflate(ca::span<const ca::byte>{source, 1000U}, wrapper::zlib);
	auto raw = ca::compress::deflate(ca::span<const ca::byte>{source, 1000U}, wrapper::none);
	if (!gzip || !zlib || !raw)
		return 40;
	if (gzip->size() != raw->size() + 18U || zlib->size() != raw->size() + 6U)
		return 41;
	if ((*gzip)[0] != 0x1FU || (*gzip)[1] != 0x8BU || (*gzip)[2] != 8U || (*gzip)[3] != 0U || (*gzip)[gzip->size() - 4U] != 0xE8U || (*gzip)[gzip->size() - 3U] != 3U)
		return 42;
	if ((*zlib)[0] != 0x78U || (static_cast<ca::u32>((*zlib)[0]) * 256U + (*zlib)[1]) % 31U != 0U)
		return 43;
	for (ca::usz i = 0U; i < raw->size(); ++i) {
		if ((*gzip)[10U + i] != (*raw)[i] || (*zlib)[2U + i] != (*raw)[i])
			return 44;
	}
	const ca::sv::str text{"compressed from text"};
	auto from_text = ca::compress::deflate(text);
	if (!from_text || !gzip->cleanup() || !zlib->cleanup() || !raw->cleanup() || !from_text->cleanup())
		return 45;

	for (int budget = 0; budget < 4; ++budget) {
		allowed = budget;
		fill(70000U, 0);
		auto packed = ca::compress::deflate(counting{}, ca::span<const ca::byte>{source, 70000U});
		if (packed) {
			if (!packed->cleanup())
				return 46;
			continue;
		}
		if (packed.error() != ca::errc::out_of_memory || live_blocks != 0)
			return 47;
	}
	allowed = 1000000;
	return live_blocks == 0 ? 0 : 48;
}
