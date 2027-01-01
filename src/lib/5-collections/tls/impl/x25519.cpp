#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/disclosed.hpp"
#include "5-collections/tls/impl/field25519.hpp"
#include "5-collections/tls/impl/x25519.hpp"


namespace {

	constexpr ca::usz SIZE = 32U;

	using element = ca::tls::impl::field25519;

} // namespace


[[nodiscard]] auto ca::tls::impl::x25519(const ca::span<const ca::byte> scalar, const ca::span<const ca::byte> point, const ca::span<ca::byte> product) noexcept -> bool {

	ca::byte k[SIZE];
	for (ca::usz i = 0U; i < SIZE; ++i)
		k[i] = scalar[i];
	k[0] &= 248U;
	k[31] &= 127U;
	k[31] |= 64U;
	element x1{};
	element::load(x1, point.data());
	element x2{{1U, 0U, 0U, 0U, 0U}};
	element z2{{0U, 0U, 0U, 0U, 0U}};
	element x3 = x1;
	element z3{{1U, 0U, 0U, 0U, 0U}};
	element a{};
	element b{};
	element c{};
	element d{};
	element aa{};
	element bb{};
	element e{};
	ca::u64 swapped = 0U;
	for (int bit = 254; bit >= 0; --bit) {
		const ca::u64 chosen = (static_cast<ca::u64>(k[bit >> 3]) >> (bit & 7)) & 1U;
		element::swap_if(swapped ^ chosen, x2, x3);
		element::swap_if(swapped ^ chosen, z2, z3);
		swapped = chosen;
		element::add(a, x2, z2);
		element::subtract(b, x2, z2);
		element::add(c, x3, z3);
		element::subtract(d, x3, z3);
		element::multiply(aa, a, a);
		element::multiply(bb, b, b);
		element::multiply(d, d, a);
		element::multiply(c, c, b);
		element::subtract(e, aa, bb);
		element::add(a, d, c);
		element::subtract(b, d, c);
		element::multiply(x3, a, a);
		element::multiply(b, b, b);
		element::multiply(z3, x1, b);
		element::multiply(x2, aa, bb);
		element::multiply_small(a, e, 121665U);
		element::add(a, a, aa);
		element::multiply(z2, e, a);
	}
	element::swap_if(swapped, x2, x3);
	element::swap_if(swapped, z2, z3);
	element::invert(z2, z2);
	element::multiply(x2, x2, z2);
	element::store(product.data(), x2);
	ca::byte any = 0U;
	for (ca::usz i = 0U; i < SIZE; ++i)
		any |= product[i];
	ca::wipe_bytes(k, sizeof(k));
	ca::wipe_bytes(&x2, sizeof(x2));
	ca::wipe_bytes(&z2, sizeof(z2));
	ca::wipe_bytes(&x3, sizeof(x3));
	ca::wipe_bytes(&z3, sizeof(z3));
	ca::wipe_bytes(&a, sizeof(a));
	ca::wipe_bytes(&b, sizeof(b));
	ca::wipe_bytes(&c, sizeof(c));
	ca::wipe_bytes(&d, sizeof(d));
	ca::wipe_bytes(&aa, sizeof(aa));
	ca::wipe_bytes(&bb, sizeof(bb));
	ca::wipe_bytes(&e, sizeof(e));
	return ca::tls::impl::disclosed(any) != 0U;
}

auto ca::tls::impl::x25519_share(const ca::span<const ca::byte> scalar, const ca::span<ca::byte> share) noexcept -> void {

	const ca::byte base[SIZE] = {9U};
	(void)ca::tls::impl::x25519(scalar, base, share);
}
