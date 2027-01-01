#ifndef ca_collections_tls_impl_chacha20_hpp
#define ca_collections_tls_impl_chacha20_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "2-vocabulary/span.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- CHACHA20 -----------------------------------------------------------

	/* @DOC ChaCha20 (RFC 8439 2.4): text, in place, becomes text xor the key stream of a 32-byte
	   key and a 12-byte nonce from block counter on; the same call encrypts and decrypts. Additions,
	   rotations and xors only: its time depends on the size of text alone. */
	auto chacha20(ca::span<const ca::byte> key, ca::span<const ca::byte> nonce, ca::u32 counter, ca::span<ca::byte> text) noexcept -> void;

	/* @DOC The first 32 bytes of the key stream of block 0: the one-time key of Poly1305 (RFC 8439
	   2.6). */
	auto chacha20_mac_key(ca::span<const ca::byte> key, ca::span<const ca::byte> nonce, ca::span<ca::byte> mac_key) noexcept -> void;

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_chacha20_hpp
