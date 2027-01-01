#ifndef ca_collections_tls_impl_nist_curves_hpp
#define ca_collections_tls_impl_nist_curves_hpp

#include "5-collections/tls/impl/curve.hpp"
#include "5-collections/tls/impl/modulus.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- NIST CURVES --------------------------------------------------------

	/* @DOC P-256 (secp256r1) and P-384 (secp384r1), FIPS 186-4 D.1.2: the prime, the order, b and
	   the base point of each. */
	inline constexpr ca::tls::impl::curve<4U> P256{
		ca::tls::impl::residue<4U>{{0xffffffffffffffffU, 0x00000000ffffffffU, 0x0000000000000000U, 0xffffffff00000001U}},
		ca::tls::impl::residue<4U>{{0xf3b9cac2fc632551U, 0xbce6faada7179e84U, 0xffffffffffffffffU, 0xffffffff00000000U}},
		ca::tls::impl::residue<4U>{{0x3bce3c3e27d2604bU, 0x651d06b0cc53b0f6U, 0xb3ebbd55769886bcU, 0x5ac635d8aa3a93e7U}},
		ca::tls::impl::residue<4U>{{0xf4a13945d898c296U, 0x77037d812deb33a0U, 0xf8bce6e563a440f2U, 0x6b17d1f2e12c4247U}},
		ca::tls::impl::residue<4U>{{0xcbb6406837bf51f5U, 0x2bce33576b315eceU, 0x8ee7eb4a7c0f9e16U, 0x4fe342e2fe1a7f9bU}},
	};

	inline constexpr ca::tls::impl::curve<6U> P384{
		ca::tls::impl::residue<6U>{{0x00000000ffffffffU, 0xffffffff00000000U, 0xfffffffffffffffeU, 0xffffffffffffffffU, 0xffffffffffffffffU, 0xffffffffffffffffU}},
		ca::tls::impl::residue<6U>{{0xecec196accc52973U, 0x581a0db248b0a77aU, 0xc7634d81f4372ddfU, 0xffffffffffffffffU, 0xffffffffffffffffU, 0xffffffffffffffffU}},
		ca::tls::impl::residue<6U>{{0x2a85c8edd3ec2aefU, 0xc656398d8a2ed19dU, 0x0314088f5013875aU, 0x181d9c6efe814112U, 0x988e056be3f82d19U, 0xb3312fa7e23ee7e4U}},
		ca::tls::impl::residue<6U>{{0x3a545e3872760ab7U, 0x5502f25dbf55296cU, 0x59f741e082542a38U, 0x6e1d3b628ba79b98U, 0x8eb1c71ef320ad74U, 0xaa87ca22be8b0537U}},
		ca::tls::impl::residue<6U>{{0x7a431d7c90ea0e5fU, 0x0a60b1ce1d7e819dU, 0xe9da3113b5f0b8c0U, 0xf8f41dbd289a147cU, 0x5d9e98bf9292dc29U, 0x3617de4a96262c6fU}},
	};

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_nist_curves_hpp
