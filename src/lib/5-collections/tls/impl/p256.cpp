#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/disclosed.hpp"
#include "5-collections/tls/impl/nist_curves.hpp"
#include "5-collections/tls/impl/p256.hpp"


namespace {

	constexpr ca::usz SIZE = 32U;

	using number = ca::tls::impl::residue<4U>;
	 using point = ca::tls::impl::curve_point<4U>;

} // namespace


[[nodiscard]] auto ca::tls::impl::p256_is_scalar(const ca::span<const ca::byte> scalar) noexcept -> bool {

	number k;
	const bool under = ca::tls::impl::disclosed(ca::tls::impl::P256.order().read(k, scalar.data()));
	const bool zero = ca::tls::impl::disclosed(ca::tls::impl::modulus<4U>::is_zero(k)) != 0U;
	ca::wipe_bytes(&k, sizeof(k));
	return under && !zero;
}

auto ca::tls::impl::p256_share(const ca::span<const ca::byte> scalar, const ca::span<ca::byte> share) noexcept -> void {

	number k;
	number x;
	number y;
	point product;
	(void)ca::tls::impl::P256.order().read(k, scalar.data());
	ca::tls::impl::P256.multiply(product, k, ca::tls::impl::P256.base());
	(void)ca::tls::impl::P256.coordinates(x, y, product);
	share[0U] = 4U;
	ca::tls::impl::modulus<4U>::write(share.data() + 1U, x);
	ca::tls::impl::modulus<4U>::write(share.data() + 1U + SIZE, y);
	ca::wipe_bytes(&k, sizeof(k));
	ca::wipe_bytes(&product, sizeof(product));
}

[[nodiscard]] auto ca::tls::impl::p256_agree(const ca::span<const ca::byte> scalar, const ca::span<const ca::byte> share, const ca::span<ca::byte> secret) noexcept -> bool {

	point theirs;
	if (share.size() != 1U + 2U * SIZE || share[0U] != 4U || !ca::tls::impl::P256.read(theirs, share.data() + 1U))
		return false;
	number k;
	number x;
	number y;
	point product;
	(void)ca::tls::impl::P256.order().read(k, scalar.data());
	ca::tls::impl::P256.multiply(product, k, theirs);
	const bool finite = ca::tls::impl::disclosed(ca::tls::impl::P256.coordinates(x, y, product));
	ca::tls::impl::modulus<4U>::write(secret.data(), x);
	ca::wipe_bytes(&k, sizeof(k));
	ca::wipe_bytes(&x, sizeof(x));
	ca::wipe_bytes(&y, sizeof(y));
	ca::wipe_bytes(&product, sizeof(product));
	return finite;
}
