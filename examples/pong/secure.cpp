// Model A over TLS 1.3: simple.cpp with an identity in the server's options. GET /ping answers pong
// on https://localhost:8443. Takes the paths of a certificate and of its key; to make a pair:
//   (one line) openssl req -x509 -newkey ec -pkeyopt ec_paramgen_curve:P-256 -nodes -subj /CN=localhost
//     -addext subjectAltName=DNS:localhost -days 30 -keyout key.pem -out cert.pem
// The cryptography is the host's libcrypto (OpenSSL 3) until ca has its own.
#include "ca/credentials.hpp"
#include "ca/file.hpp"
#include "ca/openssl.hpp"
#include "ca/serve.hpp"

/* The file at path, as much of it as fits memory. */
[[nodiscard]] static auto read_file(const char* const path, const ca::span<char> memory) noexcept -> ca::result<ca::sv::str> {

	const auto fd = ca::sys::open(path, 0, 0);
	if (!fd)
		return fd.propagate();
	const auto size = ca::sys::read(*fd, memory);
	const auto closed = ca::sys::close(*fd);
	if (!size)
		return size.propagate();
	if (!closed)
		return closed.propagate();
	return ca::sv::str{memory.data(), *size};
}

auto main(const int count, const char* const* const arguments) -> int {

	if (count != 3)
		return 1;
	char chain[16384];
	char key[8192];
	const auto chain_text = read_file(arguments[1], chain);
	const auto key_text = read_file(arguments[2], key);
	if (!chain_text || !key_text)
		return 2;

	auto openssl = ca::tls::openssl::make();
	if (!openssl)
		return 3;
	auto credentials = ca::tls::credentials<>::make(openssl->crypto(), *chain_text, *key_text);
	if (!credentials)
		return 4;
	const auto done = ca::http::serve(ca::sys::ipv4_endpoint::loopback(8443U), [](ca::http::exchange& x, const ca::sv::str body) noexcept -> ca::result<void> {
		if (x.path() == "/ping")
			return x.respond(200U, {{"content-type", "text/plain"}}, "pong\n");
		if (x.path() == "/echo")
			return x.respond(200U, body);
		return ca::http::refuse(404U);
	}, {.tls = credentials->identity()});
	return done ? 0 : 5;
}
