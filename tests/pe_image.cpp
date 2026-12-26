// expect: exit 0
// link: both
// ca::pe::image over an image made here: headers, sections, exports by name and ordinal, a
// forwarder, thread-local storage; then with every byte of its headers and tables changed in turn,
// and cut short: nothing is read outside of it.
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/pe/image.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "6-resources/dl/impl/thread_image.hpp"

namespace {

	constexpr ca::usz PAGE = 0x1000U;
	constexpr ca::usz SIZE = 3U * PAGE;
	constexpr ca::u32 EXPORTS = 0x2000U;

	/* The names are after the tables, sorted. */
	struct exports final {
		ca::pe::export_table table;
		ca::u32 functions[4];
		ca::u32 names[3];
		ca::u16 ordinals[4];
		char text[40];
	};

	constexpr ca::u32 TEXT = EXPORTS + __builtin_offsetof(exports, text);

	alignas(16) ca::byte bytes[SIZE];

	/* Reads everything there is; the sum keeps the reads. */
	auto read_all(const ca::span<const ca::byte> from) noexcept -> ca::usz {

		const auto image = ca::pe::image::at(from);
		if (!image)
			return 0U;
		ca::usz sum = image->name().size();
		for (const ca::pe::section_header& section : image->sections())
			sum += section._offset;
		for (ca::u32 i = 0U; i < 20U; ++i) {
			for (const ca::byte b : image->directory(i))
				sum += b;
		}
		for (const ca::pe::import_table& table : image->imports()) {
			for (const ca::u64 word : image->words(table._wanted))
				sum += static_cast<ca::usz>(word) + image->string(word).size();
		}
		for (const char* const name : {"alpha", "beta", "gamma", "zeta", ""}) {
			const auto found = image->find(ca::sv::str{name});
			sum += found ? found->_forwarder.size() + found->_address : 0U;
		}
		for (ca::u32 i = 0U; i < 12U; ++i)
			sum += image->find(i) ? 1U : 0U;
		if (const auto table = image->thread_locals())
			sum += static_cast<ca::usz>(table->_begin);
		return sum;
	}

} // namespace

auto main(void) -> int {

	const ca::byte start[] = {1U, 2U, 3U, 4U, 5U};
	auto file = ca::dl::impl::make_thread_image(start, 11U, 0U);
	if (!file)
		return 1;
	ca::copy_bytes(bytes, file->data(), 0x400U);
	ca::copy_bytes(bytes + PAGE, file->data() + 0x400U, file->size() - 0x400U);
	if (!file->cleanup())
		return 2;
	const ca::u32 at = *reinterpret_cast<const ca::u32*>(bytes + 60U);
	auto& headers = *reinterpret_cast<ca::pe::headers*>(bytes + at);
	headers._image_size = SIZE;
	headers._directories[ca::pe::directories::exports] = ca::pe::directory{EXPORTS, sizeof(exports)};
	*reinterpret_cast<exports*>(bytes + EXPORTS) = exports{
		{0U, 0U, {0U, 0U}, TEXT, 5U, 4U, 3U, EXPORTS + __builtin_offsetof(exports, functions), EXPORTS + __builtin_offsetof(exports, names), EXPORTS + __builtin_offsetof(exports, ordinals)},
		{0x1010U, 0x1020U, TEXT + 23U, 0U},
		{TEXT + 6U, TEXT + 12U, TEXT + 17U},
		{1U, 0U, 2U, 0U},
		"x.dll\0alpha\0beta\0gamma\0other.name",
	};

	const auto image = ca::pe::image::at(bytes);
	if (!image || image->name() != "x.dll" || image->headers()._machine != ca::pe::machines::x86_64 || image->bytes().size() != SIZE)
		return 3;
	if (image->sections().size() != 1U || image->sections()[0U]._offset != PAGE || !image->imports().empty())
		return 4;
	const ca::usz base = reinterpret_cast<ca::usz>(bytes);
	const auto alpha = image->find("alpha");
	const auto beta = image->find("beta");
	const auto gamma = image->find("gamma");
	if (!alpha || alpha->_address != base + 0x1020U || !beta || beta->_address != base + 0x1010U || !gamma || gamma->_forwarder != "other.name")
		return 5;
	if (image->find("") || image->find("alph") || image->find("alphas") || image->find("zeta") || !image->find(5U) || !image->find(7U) || image->find(8U) || image->find(9U) || image->find(4U))
		return 6;
	const auto table = image->thread_locals();
	if (!table || table->_end - table->_begin != sizeof(start) || table->_zeros_size != 11U)
		return 7;
	if (ca::pe::image{}.find("alpha") || !ca::pe::image{}.sections().empty() || !ca::pe::image{}.directory(0U).empty() || ca::pe::image{}.headers()._signature != 0U)
		return 8;

	volatile ca::usz sum = 0U;
	for (const ca::usz first : {ca::usz{0U}, PAGE, ca::usz{EXPORTS}}) {
		for (ca::usz i = 0U; i < 0x200U; ++i) {
			const ca::byte kept = bytes[first + i];
			for (const ca::byte value : {ca::byte{0U}, ca::byte{0x7FU}, ca::byte{0xFFU}, static_cast<ca::byte>(kept ^ 1U)}) {
				bytes[first + i] = value;
				sum = sum + read_all(bytes);
			}
			bytes[first + i] = kept;
		}
	}
	headers._image_size = 0U;
	for (ca::usz size = 0U; size < SIZE; size += 7U) {
		ca::dynamic_array<ca::byte> cut{};
		if (!cut.resize(size))
			return 9;
		ca::copy_bytes(cut.data(), bytes, size);
		sum = sum + read_all(ca::span<const ca::byte>{cut.data(), cut.size()});
		if (!cut.cleanup())
			return 10;
	}
	return read_all(bytes) != 0U ? 0 : 11;
}
