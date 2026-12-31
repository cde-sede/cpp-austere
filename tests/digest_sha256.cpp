// expect: exit 0
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/usz.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "5-collections/digest/hmac_sha256.hpp"
#include "5-collections/digest/sha256.hpp"
#include "5-collections/encode/hex_encode.hpp"

using bytes = ca::span<const ca::byte>;

static ca::byte data[100003];

[[nodiscard]] static auto is(const ca::sha256::digest_type& digest, const ca::sv::str expected) noexcept -> bool {

	auto text = ca::hex_encode(digest);
	if (!text)
		return false;
	const bool same = text->view() == expected;
	return text->cleanup() && same;
}

auto main(void) -> int {
	ca::u32 state = 77U;
	for (ca::byte& value : data) {
		state = state * 1664525U + 1013904223U;
		value = static_cast<ca::byte>(state >> 24U);
	}

	// FIPS 180-4, and Python's hashlib on the same bytes: every length around a block's end.
	if (!is(ca::sha256::of(ca::sv::str{"abc"}), "ba7816bf8f01cfea414140de5dae2223b00361a396177a9cb410ff61f20015ad")
		|| !is(ca::sha256::of(bytes{}), "e3b0c44298fc1c149afbf4c8996fb92427ae41e4649b934ca495991b7852b855")
		|| !is(ca::sha256::of(ca::sv::str{"abcdbcdecdefdefgefghfghighijhijkijkljklmklmnlmnomnopnopq"}), "248d6a61d20638b8e5c026930c3e6039a33ce45964ff2167f6ecedd419db06c1"))
		return 1;
	if (!is(ca::sha256::of(data), "9b4d64afbef0d6ce3d1db0e4badc51af539f49a2f7ffd54e78e392094ef403c1")
		|| !is(ca::sha256::of(bytes{data, 55U}), "f34dcd4ce1ecfb7d35060e6b047106cb9a737d22bcbb5ecf3e0aa6232ad0417e")
		|| !is(ca::sha256::of(bytes{data, 56U}), "5c96027bd70dcf7f129ffb558eca4ec0eb35912b3c98a18f3884da1c605a8405")
		|| !is(ca::sha256::of(bytes{data, 63U}), "0d8e6d3a5a7ed581abe4fd611a4422d9a393f21ce2214d2bc4f02e45cd04f4ac")
		|| !is(ca::sha256::of(bytes{data, 64U}), "386e0bfbdde34df6d524d7658d4f3369845fe9e2614f643b3dfe28dae563b6ff")
		|| !is(ca::sha256::of(bytes{data, 65U}), "4b3a4b01e31ad8414a484dd254c74e9316542e10d84d7bb6bc8b93357a838b51")
		|| !is(ca::sha256::of(bytes{data, 119U}), "1b35d52ebf2f2e287d1d87c9553f6abc88d84728ef19f0c0637912bd366a2e4d")
		|| !is(ca::sha256::of(bytes{data, 120U}), "e6e98357c7e63b587b32baf788b9a27e3a14ff58d81165a8b1abe60653a2c303"))
		return 2;

	// In pieces of every size, the same digest; finish leaves the object as new; a copy goes its own way.
	for (ca::usz piece = 1U; piece < 200U; ++piece) {
		ca::sha256 hash;
		for (ca::usz at = 0U; at < 1000U; at += piece)
			hash.add(bytes{data + at, at + piece < 1000U ? piece : 1000U - at});
		if (hash.finish() != ca::sha256::of(bytes{data, 1000U}))
			return 3;
		if (hash.finish() != ca::sha256::of(bytes{}))
			return 4;
	}
	ca::sha256 hash;
	hash.add(bytes{data, 100U});
	ca::sha256 copy = hash;
	hash.add(bytes{data + 100U, 20U});
	if (copy.finish() != ca::sha256::of(bytes{data, 100U}) || !is(hash.finish(), "e6e98357c7e63b587b32baf788b9a27e3a14ff58d81165a8b1abe60653a2c303"))
		return 5;

	// RFC 4231, cases 1, 2 and 6, and keys of a block and one byte more.
	ca::byte key[131];
	for (ca::byte& value : key)
		value = 0x0BU;
	if (!is(ca::hmac_sha256::of(bytes{key, 20U}, ca::sv::str{"Hi There"}), "b0344c61d8db38535ca8afceaf0bf12b881dc200c9833da726e9376c2e32cff7")
		|| !is(ca::hmac_sha256::of(ca::sv::str{"Jefe"}, ca::sv::str{"what do ya want for nothing?"}), "5bdcc146bf60754e6a042426089575c75a003f089d2739839dec58b964ec3843"))
		return 6;
	for (ca::byte& value : key)
		value = 0xAAU;
	if (!is(ca::hmac_sha256::of(key, ca::sv::str{"Test Using Larger Than Block-Size Key - Hash Key First"}), "60e431591ee0b67f0d8a26aacbf5b77f8e0bc6213728c5140546040f0ee37f54")
		|| !is(ca::hmac_sha256::of(bytes{data, 64U}, bytes{data, 1000U}), "4a09778befb3e017349717ec0743160c9850992070b90f1dfb19e0f6764fd028")
		|| !is(ca::hmac_sha256::of(bytes{data, 65U}, bytes{data, 1000U}), "309c00018268a7c38916292b135c73a50178d3b743339f746b3e93aad49efe5c")
		|| !is(ca::hmac_sha256::of(bytes{}, bytes{}), "b613679a0814d9ec772f95d778c35fc5ff1697c493715653c6c712144292c5ad"))
		return 7;

	ca::hmac_sha256 mac{bytes{data, 64U}};
	mac.add(bytes{data, 1U}).add(bytes{data + 1U, 998U}).add(bytes{data + 999U, 1U});
	const ca::sha256::digest_type tag = mac.finish();
	if (!is(tag, "4a09778befb3e017349717ec0743160c9850992070b90f1dfb19e0f6764fd028"))
		return 8;
	mac.add(bytes{data, 1000U});
	if (mac.finish() != tag)
		return 9;

	if (!ca::hmac_sha256::verify(bytes{data, 64U}, bytes{data, 1000U}, tag))
		return 10;
	if (ca::hmac_sha256::verify(bytes{data, 63U}, bytes{data, 1000U}, tag) || ca::hmac_sha256::verify(bytes{data, 64U}, bytes{data, 999U}, tag)
		|| ca::hmac_sha256::verify(bytes{data, 64U}, bytes{data, 1000U}, bytes{tag.data(), 31U}) || ca::hmac_sha256::verify(bytes{data, 64U}, bytes{data, 1000U}, bytes{}))
		return 11;
	for (ca::usz i = 0U; i < 32U; ++i) {
		ca::sha256::digest_type wrong = tag;
		wrong[i] ^= 0x10U;
		if (ca::hmac_sha256::verify(bytes{data, 64U}, bytes{data, 1000U}, wrong))
			return 12;
	}
	return 0;
}
