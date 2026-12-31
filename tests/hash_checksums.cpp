// expect: exit 0
#include "1-primitives/hash/adler32.hpp"
#include "1-primitives/hash/crc32.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"

static ca::u8 data[100003];

auto main(void) -> int {
	if (ca::crc32("123456789", 9U) != 0xCBF4'3926U || ca::adler32("Wikipedia", 9U) != 0x11E6'0398U)
		return 1;
	if (ca::crc32(nullptr, 0U) != 0U || ca::adler32(nullptr, 0U) != 1U)
		return 2;
	ca::u32 state = 77U;
	for (ca::u8& value : data) {
		state = state * 1664525U + 1013904223U;
		value = static_cast<ca::u8>(state >> 24U);
	}
	if (ca::crc32(data, sizeof(data)) != 0x1A92'A3BFU || ca::adler32(data, sizeof(data)) != 0x2081'B004U)
		return 3;
	if (ca::crc32(data, 13U) != 0xDBD8'4328U || ca::adler32(data, 13U) != 0x25C1'05E7U)
		return 4;
	const ca::usz cuts[6] = {0U, 1U, 7U, 8U, 4099U, 100003U};
	for (const ca::usz cut : cuts) {
		if (ca::crc32(data + cut, sizeof(data) - cut, ca::crc32(data, cut)) != 0x1A92'A3BFU)
			return 5;
		if (ca::adler32(data + cut, sizeof(data) - cut, ca::adler32(data, cut)) != 0x2081'B004U)
			return 6;
	}
	for (ca::u8& value : data)
		value = 0xFFU;
	return ca::crc32(data, 100000U) == 0x68C6'CEC4U && ca::adler32(data, 100000U) == 0x149A'302CU ? 0 : 7;
}
