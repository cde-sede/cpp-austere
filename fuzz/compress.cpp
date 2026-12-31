// ca::compress on arbitrary input. inflate, in each wrapper, of bytes that claim to be compressed:
// it ends with data within the limit or with an error, never past the end of what it was given.
// deflate of any bytes: inflate gives them back, in each wrapper, and the same bytes come out of
// compressing them twice.
#include "5-collections/compress/deflate.hpp"
#include "5-collections/compress/inflate.hpp"
#include "5-collections/compress/wrapper.hpp"
#include "fuzz/fuzz.hpp"

namespace {

	using ca::compress::wrapper;

	constexpr ca::usz LIMIT = 1U << 20U;
	constexpr wrapper WRAPPERS[3] = {wrapper::none, wrapper::zlib, wrapper::gzip};

	auto reads(const ca::span<const ca::byte> data) noexcept -> void {
		for (const wrapper kind : WRAPPERS) {
			auto out = ca::compress::inflate(data, kind, LIMIT);
			if (!out)
				continue;
			fuzz::require(out->size() <= LIMIT, "inflate: more than the limit");
			auto again = ca::compress::deflate(*out, kind);
			fuzz::require(again.ok(), "deflate: of what inflate gave");
			auto back = ca::compress::inflate(*again, kind, LIMIT);
			fuzz::require(back.ok() && back->size() == out->size(), "inflate: of what deflate made");
			for (ca::usz i = 0U; i < out->size(); ++i)
				fuzz::require((*back)[i] == (*out)[i], "round trip: a byte differs");
			static_cast<void>(out->cleanup());
			static_cast<void>(again->cleanup());
			static_cast<void>(back->cleanup());
		}
	}

	auto writes(const ca::span<const ca::byte> data) noexcept -> void {
		for (const wrapper kind : WRAPPERS) {
			auto packed = ca::compress::deflate(data, kind);
			auto twice = ca::compress::deflate(data, kind);
			fuzz::require(packed.ok() && twice.ok() && packed->size() == twice->size(), "deflate: two runs differ");
			for (ca::usz i = 0U; i < packed->size(); ++i)
				fuzz::require((*packed)[i] == (*twice)[i], "deflate: two runs differ");
			fuzz::require(packed->size() <= data.size() + 18U + 5U * (data.size() / 32768U + 1U), "deflate: grew too much");
			auto back = ca::compress::inflate(*packed, kind, data.size());
			fuzz::require(back.ok() && back->size() == data.size(), "inflate: of what deflate made");
			for (ca::usz i = 0U; i < data.size(); ++i)
				fuzz::require((*back)[i] == data[i], "round trip: a byte differs");
			if (data.size() != 0U) {
				const auto short_of = ca::compress::inflate(*packed, kind, data.size() - 1U);
				fuzz::require(!short_of.ok(), "inflate: past the limit");
			}
			static_cast<void>(packed->cleanup());
			static_cast<void>(twice->cleanup());
			static_cast<void>(back->cleanup());
		}
	}

} // namespace

extern "C" auto LLVMFuzzerTestOneInput(const ca::u8* const data, const ca::usz size) -> int {
	fuzz::input in{data, size};
	const bool compressed = in.take<ca::u8>() % 2U == 0U;
	const ca::span<const ca::u8> rest = in.rest();
	const ca::span<const ca::byte> bytes{reinterpret_cast<const ca::byte*>(rest.data()), rest.size()};
	if (compressed)
		reads(bytes);
	else
		writes(bytes);
	return 0;
}
