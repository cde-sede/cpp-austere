#!/usr/bin/env python3
"""Writes tests/tls/vectors_*.hpp: the published test vectors ca's own cryptography
(ca::tls::native) is checked against in tests/tls_native.cpp.

    tooling/gen_crypto_vectors.py [--clean | --fclean]

- X25519, ChaCha20-Poly1305 and AES-128-GCM: Project Wycheproof (C2SP/wycheproof, testvectors_v1), at the
  commit pinned below. Edge cases of the field arithmetic, points of small order and on the twist,
  non-canonical points, and for the ciphers tags and texts made to hit the limits of Poly1305, counters
  of GCM that wrap, and forgeries that must be refused. Of the ciphers', those with a 12-byte nonce
  and a 16-byte tag, and of AES-GCM's those with a 16-byte key: TLS has no other.
- P-256's key agreement, ECDSA on P-256 and P-384, Ed25519: Wycheproof also. Points off the curve,
  written compressed or of the wrong size, scalars at the edges of the order, signatures with r or s
  zero, the order or more, encodings that are not DER, and signatures made to hit special cases of
  the point arithmetic.
- RSA: Wycheproof also, RSASSA-PSS with SHA-256 and a salt of 32 bytes and RSASSA-PKCS1-v1_5 with
  SHA-256, SHA-384 and SHA-512, on keys of 2048, 3072 and 4096 bits: paddings that are almost
  right, encodings of the hash that are not the one there is (among them the one without its NULL,
  which Wycheproof lets a library take and ca refuses), signatures the modulus or more.
- Certificates: x509-limbo (C2SP/x509-limbo, limbo.json) at the commit pinned below: chains to judge
  for a server name at a time, from RFC 5280, the Web PKI's rules, CVEs, and BetterTLS's name
  constraints and path building. All of its cases for servers but BetterTLS's, of which one in
  forty (ca was run once on all 9769: the same verdicts), and but those with a certificate over 20000
  characters. LIMBO_DIFFERS lists the cases where
  ca's verdict is not limbo's, each with why: rules of a profile that ca does not check.
- SHA-256, SHA-384 and SHA-512: the byte-oriented short and long messages of NIST's CAVP
  (shabytetestvectors.zip).
- AES-128-GCM also: NIST's CAVP (gcmtestvectors.zip), encryptions and decryptions.

The files are downloaded once into build/vectors/. --clean removes them, --fclean also the
headers (see cleanup.py).
"""

import argparse
import base64
import datetime
import io
import json
import os
import re
import sys
import urllib.request
import zipfile

sys.dont_write_bytecode = True
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import cleanup  # noqa: E402

WYCHEPROOF_COMMIT = 'cb2308fa39a7451e03405ef4796d62dc9924d82d'
WYCHEPROOF = f'https://raw.githubusercontent.com/C2SP/wycheproof/{WYCHEPROOF_COMMIT}/testvectors_v1/'
CAVP = 'https://csrc.nist.gov/CSRC/media/Projects/Cryptographic-Algorithm-Validation-Program/documents/shs/shabytetestvectors.zip'

LIMBO_COMMIT = '2f39cd2649935536ee189d3bdac9fa3e46288543'
LIMBO = f'https://raw.githubusercontent.com/C2SP/x509-limbo/{LIMBO_COMMIT}/limbo.json'

# The time cases without one are judged at: 2026-05-28, when their certificates are valid.
LIMBO_TIME = 1780000000

# Cases with a certificate over this many characters of PEM are left out: those made to cost, whose
# certificates are longer than a string of C++ may be.
LIMBO_LARGEST = 20000

# Where ca's verdict is not limbo's, and why.
LIMBO_DIFFERS = {
	'a certificate must be able to sign to be a server\'s (TLS 1.3), an authority\'s is not': [
		'pathlen::validation-ignores-pathlen-in-leaf', 'rfc5280::ca-as-leaf',
	],
	'key identifiers are not asked for': [
		'rfc5280::aki::leaf-missing-aki', 'rfc5280::aki::intermediate-missing-aki', 'rfc5280::aki::cross-signed-root-missing-aki',
		'rfc5280::ski::root-missing-ski', 'rfc5280::ski::intermediate-missing-ski', 'webpki::aki::root-with-aki-missing-keyidentifier',
		'webpki::aki::root-with-aki-authoritycertissuer', 'webpki::aki::root-with-aki-authoritycertserialnumber',
		'webpki::aki::root-with-aki-all-fields', 'webpki::aki::root-with-aki-ski-mismatch',
	],
	'whether an extension is marked critical is not judged, only that a critical one is known': [
		'rfc5280::nc::permitted-dns-match-noncritical', 'rfc5280::san::noncritical-with-empty-subject',
		'rfc5280::root-non-critical-basic-constraints', 'webpki::san::san-critical-with-nonempty-subject', 'webpki::eku::ee-critical-eku',
	],
	'constraints on names: an empty list and a name that begins with a dot are taken as OpenSSL takes them': [
		'rfc5280::nc::permitted-empty-sequence-excluded-nonempty', 'rfc5280::nc::permitted-nonempty-excluded-empty-sequence',
		'rfc5280::nc::invalid-dnsname-leading-period',
	],
	'policies are not asked of a path': ['rfc5280::pc::ica-noncritical-pc'],
	'serial numbers and subjects are not judged': ['rfc5280::serial::too-long', 'rfc5280::serial::zero', 'rfc5280::ca-empty-subject'],
	'an underscore is let in a host name': ['rfc5280::san::underscore-dns'],
	'what else a server\'s certificate says it is for is not judged': [
		'rfc5280::leaf-ku-keycertsign', 'webpki::ee-basicconstraints-ca', 'webpki::eku::ee-anyeku', 'webpki::eku::ee-without-eku', 'webpki::eku::root-has-eku',
	],
	'ML-DSA is not known': ['rfc9881::ml-dsa-44', 'rfc9881::ml-dsa-65', 'rfc9881::ml-dsa-87'],
	'the common name of a subject is never read, a server is named by subjectAltName alone': [
		'webpki::cn::ipv4-hex-mismatch', 'webpki::cn::ipv4-leading-zeros-mismatch', 'webpki::cn::ipv6-uppercase-mismatch',
		'webpki::cn::ipv6-uncompressed-mismatch', 'webpki::cn::ipv6-non-rfc5952-mismatch', 'webpki::cn::punycode-not-in-san',
		'webpki::cn::utf8-vs-punycode-mismatch', 'webpki::cn::not-in-san', 'webpki::cn::case-mismatch',
	],
	'no list of public suffixes': ['webpki::san::public-suffix-multi-label-wildcard-san'],
	'where to fetch an issuer is not read': ['webpki::malformed-aia'],
	'an RSA modulus need not be a whole number of bytes': [
		'webpki::forbidden-rsa-not-divisible-by-8-in-root', 'webpki::forbidden-rsa-key-not-divisible-by-8-in-leaf',
	],
}

GCM = 'https://csrc.nist.gov/CSRC/media/Projects/Cryptographic-Algorithm-Validation-Program/documents/mac/gcmtestvectors.zip'

CACHE = os.path.join(cleanup.REPO, 'build', 'vectors')
TESTS = os.path.join(cleanup.REPO, 'tests', 'tls')
NAMES = ('sha256', 'sha384', 'sha512', 'chacha20_poly1305', 'aes128_gcm', 'x25519', 'p256', 'ecdsa_p256', 'ecdsa_p384', 'ed25519', 'rsa_pss', 'rsa_pkcs1', 'x509')
OUTPUTS = [os.path.join(TESTS, f'vectors_{name}.hpp') for name in NAMES]


def fetch(url, name):
	path = os.path.join(CACHE, name)
	if not os.path.exists(path):
		os.makedirs(CACHE, exist_ok=True)
		print(f'  download {url}', file=sys.stderr)
		request = urllib.request.Request(url, headers={'User-Agent': 'curl/8'})
		with urllib.request.urlopen(request, timeout=120) as response:
			data = response.read()
		with open(path + '.part', 'wb') as f:
			f.write(data)
		os.replace(path + '.part', path)
	with open(path, 'rb') as f:
		return f.read()


def wycheproof(name):
	return json.loads(fetch(WYCHEPROOF + name, name))


def write(name, source, struct, constants, rows):
	lines = [
		f'// Generated by tooling/gen_crypto_vectors.py from {source}; do not edit.',
		f'#ifndef ca_tests_tls_vectors_{name}_hpp',
		f'#define ca_tests_tls_vectors_{name}_hpp',
		'',
		'namespace tls_test {',
		'',
	]
	lines += ['\t' + line if line else '' for line in struct]
	lines.append('')
	lines += [f'\tinline constexpr unsigned long {key} = {value}U;' for key, value in constants]
	if constants:
		lines.append('')
	lines.append(f'\tinline constexpr {name}_vector {name.upper()}_VECTORS[] = {{')
	lines += ['\t\t{' + ', '.join(row) + '},' for row in rows]
	lines += ['\t};', '', '} // namespace tls_test', '', f'#endif // ca_tests_tls_vectors_{name}_hpp', '']
	path = os.path.join(TESTS, f'vectors_{name}.hpp')
	with open(path, 'w', encoding='ascii') as f:
		f.write('\n'.join(lines))
	print(f'gen_crypto_vectors: {os.path.relpath(path, cleanup.REPO)}: {len(rows)} vectors', file=sys.stderr)


def text(value):
	return f'"{value}"'


def flag(value):
	return 'true' if value else 'false'


def sha(bits):
	archive = zipfile.ZipFile(io.BytesIO(fetch(CAVP, 'shabytetestvectors.zip')))
	rows = []
	for part in (f'SHA{bits}ShortMsg.rsp', f'SHA{bits}LongMsg.rsp'):
		body = archive.read(f'shabytetestvectors/{part}').decode('ascii')
		for size, message, digest in re.findall(r'Len = (\d+)\s+Msg = ([0-9a-f]+)\s+MD = ([0-9a-f]+)', body):
			message = message[:int(size) // 4]
			assert len(message) == int(size) // 4 and len(digest) == bits // 4
			rows.append((text(message), text(digest)))
	write(f'sha{bits}', f'NIST CAVP, shabytetestvectors.zip (SHA{bits}ShortMsg.rsp, SHA{bits}LongMsg.rsp)', [
		'/* A message and its digest, in hexadecimal. */',
		f'struct sha{bits}_vector final {{',
		'\t\tconst char* message;',
		'\t\tconst char* digest;',
		'};',
	], [(f'SHA{bits}_LONGEST', max(len(row[0]) - 2 for row in rows) // 2)], rows)


def sealed(name, source, key_bits, more=(), more_source=''):
	rows = []
	for group in wycheproof(source)['testGroups']:
		if group['ivSize'] != 96 or group['keySize'] != key_bits or group['tagSize'] != 128:
			continue
		for t in group['tests']:
			assert t['result'] in ('valid', 'invalid')
			rows.append((str(t['tcId']), text(t['key']), text(t['iv']), text(t['aad']), text(t['msg']), text(t['ct']), text(t['tag']), flag(t['result'] == 'valid')))
	rows += more
	write(name, f'Project Wycheproof, testvectors_v1/{source} at {WYCHEPROOF_COMMIT}{more_source}', [
		'/* A number (Wycheproof\'s, or past 10000 for others), then in hexadecimal a key, a nonce, what is authenticated only, a text,',
		'   that text encrypted and its tag; valid is false when opening must fail, and text is then',
		'   empty. */',
		f'struct {name}_vector final {{',
		'\t\tint id;',
		'\t\tconst char* key;',
		'\t\tconst char* nonce;',
		'\t\tconst char* header;',
		'\t\tconst char* text;',
		'\t\tconst char* sealed;',
		'\t\tconst char* tag;',
		'\t\tbool valid;',
		'};',
	], [(f'{name.upper()}_LONGEST', max(max(len(row[3]), len(row[5])) - 2 for row in rows) // 2)], rows)


def nist_gcm():
	"""Those of NIST's CAVP for 16-byte keys, 12-byte nonces and 16-byte tags: the encryptions,
	then the decryptions, of which some must fail."""
	archive = zipfile.ZipFile(io.BytesIO(fetch(GCM, 'gcmtestvectors.zip')))
	rows = []
	for base, part in ((10000, 'gcmEncryptExtIV128.rsp'), (20000, 'gcmDecrypt128.rsp')):
		body = archive.read(part).decode('ascii')
		sections = re.split(r'\[Keylen = (\d+)\]\s+\[IVlen = (\d+)\]\s+\[PTlen = (\d+)\]\s+\[AADlen = (\d+)\]\s+\[Taglen = (\d+)\]', body)
		for i in range(1, len(sections), 6):
			key_bits, nonce_bits, _, _, tag_bits = map(int, sections[i:i + 5])
			if (key_bits, nonce_bits, tag_bits) != (128, 96, 128):
				continue
			for case in re.split(r'Count = \d+', sections[i + 5])[1:]:
				fields = dict(re.findall(r'^(\w+) = ?([0-9a-f]*)\s*$', case, re.M))
				valid = 'FAIL' not in case
				assert valid == ('PT' in fields)
				rows.append((str(base + len(rows)), text(fields['Key']), text(fields['IV']), text(fields['AAD']), text(fields.get('PT', '')), text(fields['CT']), text(fields['Tag']), flag(valid)))
	return rows


def x25519():
	rows = []
	for group in wycheproof('x25519_test.json')['testGroups']:
		assert group['curve'] == 'curve25519'
		for t in group['tests']:
			assert t['result'] in ('valid', 'acceptable')
			zero = 'ZeroSharedSecret' in t['flags']
			assert zero == (int(t['shared'], 16) == 0)
			rows.append((str(t['tcId']), text(t['private']), text(t['public']), text(t['shared']), flag(zero)))
	write('x25519', f'Project Wycheproof, testvectors_v1/x25519_test.json at {WYCHEPROOF_COMMIT}', [
		'/* Wycheproof\'s number, then in hexadecimal a scalar, a point and their product; zero when the',
		'   product is all zero, which an agreement refuses. */',
		'struct x25519_vector final {',
		'\t\tint id;',
		'\t\tconst char* scalar;',
		'\t\tconst char* point;',
		'\t\tconst char* product;',
		'\t\tbool zero;',
		'};',
	], [], rows)


def p256():
	"""A share is refused unless it is 65 bytes, 4 first, of a point of the curve: TLS 1.3 has no
	other (RFC 8446 4.2.8.2), so Wycheproof's compressed points are refusals here."""
	rows = []
	for group in wycheproof('ecdh_secp256r1_ecpoint_test.json')['testGroups']:
		assert group['curve'] == 'secp256r1'
		for t in group['tests']:
			scalar = int(t['private'], 16)
			valid = t['result'] in ('valid', 'acceptable') and len(t['public']) == 130 and t['public'].startswith('04')
			assert t['result'] != 'valid' or valid
			assert not valid or len(t['shared']) == 64
			assert not valid or scalar < 1 << 256
			rows.append((str(t['tcId']), text(f'{scalar % (1 << 256):064x}'), text(t['public']), text(t['shared'] if valid else ''), flag(valid)))
	write('p256', f'Project Wycheproof, testvectors_v1/ecdh_secp256r1_ecpoint_test.json at {WYCHEPROOF_COMMIT}', [
		'/* Wycheproof\'s number, then in hexadecimal a scalar, a share and what the two agree on; valid',
		'   is false when the share must be refused, and shared is then empty. */',
		'struct p256_vector final {',
		'\t\tint id;',
		'\t\tconst char* scalar;',
		'\t\tconst char* share;',
		'\t\tconst char* shared;',
		'\t\tbool valid;',
		'};',
	], [], rows)


def signed(name, source, key_of, either=False):
	"""either: whether the source has signatures it lets a library take or refuse (Ed25519's by
	keys of small order, which pass the equation without the cofactor and not the one with)."""
	rows = []
	for group in wycheproof(source)['testGroups']:
		key = key_of(group)
		for t in group['tests']:
			assert t['result'] in ('valid', 'invalid') or (either and t['result'] == 'acceptable'), t
			rows.append((str(t['tcId']), text(key), text(t['msg']), text(t['sig']), flag(t['result'] == 'valid'), flag(t['result'] == 'acceptable')))
	write(name, f'Project Wycheproof, testvectors_v1/{source} at {WYCHEPROOF_COMMIT}', [
		'/* Wycheproof\'s number, then in hexadecimal a public key, a message and a signature; valid is',
		'   whether the signature is the message\'s, unless either: a library may then say one or the other. */',
		f'struct {name}_vector final {{',
		'\t\tint id;',
		'\t\tconst char* key;',
		'\t\tconst char* message;',
		'\t\tconst char* signature;',
		'\t\tbool valid;',
		'\t\tbool either;',
		'};',
	], [(f'{name.upper()}_LONGEST', max(max(len(row[2]), len(row[3])) - 2 for row in rows) // 2)], rows)


def bare(number):
	"""The hexadecimal of a number without the zero bytes it begins with."""
	digits = number.lstrip('0')
	return digits if len(digits) % 2 == 0 else '0' + digits


def rsa(name, sources):
	"""sources: (file, hash) pairs, the hash as ca::tls::impl::rsa_hash numbers them. Keys are
	written once each; a vector names its key by its place."""
	keys = []
	rows = []
	for number, (source, hash_number) in enumerate(sources):
		for group in wycheproof(source)['testGroups']:
			assert group['sha'] == ('SHA-256', 'SHA-384', 'SHA-512')[hash_number]
			assert name != 'rsa_pss' or (group['mgfSha'], int(group['sLen'])) == ('SHA-256', 32)
			key = (text(bare(group['publicKey']['modulus'])), text(bare(group['publicKey']['publicExponent'])))
			if key not in keys:
				keys.append(key)
			for t in group['tests']:
				assert t['result'] in ('valid', 'invalid') or t['flags'] == ['MissingNull'], t
				rows.append((str(1000 * number + t['tcId']), str(keys.index(key)), str(hash_number), text(t['msg']), text(t['sig']), flag(t['result'] == 'valid')))
	upper = name.upper()
	lines = [
		f'// Generated by tooling/gen_crypto_vectors.py from Project Wycheproof, testvectors_v1/ at {WYCHEPROOF_COMMIT}:',
		*[f'// {source}' for source, _ in sources],
		'// Do not edit.',
		f'#ifndef ca_tests_tls_vectors_{name}_hpp',
		f'#define ca_tests_tls_vectors_{name}_hpp',
		'',
		'namespace tls_test {',
		'',
		'\t/* A public key in hexadecimal, big-endian. */',
		f'\tstruct {name}_key final {{',
		'\t\t\tconst char* modulus;',
		'\t\t\tconst char* exponent;',
		'\t};',
		'',
		'\t/* Wycheproof\'s number past a thousand per file, the place of a key, the hash (0 for SHA-256, 1',
		'\t   for SHA-384, 2 for SHA-512), then in hexadecimal a message and a signature; valid is whether',
		'\t   the signature is the message\'s. */',
		f'\tstruct {name}_vector final {{',
		'\t\t\tint id;',
		'\t\t\tint key;',
		'\t\t\tint hash;',
		'\t\t\tconst char* message;',
		'\t\t\tconst char* signature;',
		'\t\t\tbool valid;',
		'\t};',
		'',
		f'\tinline constexpr unsigned long {upper}_LONGEST = {max(max(len(row[3]), len(row[4])) - 2 for row in rows) // 2}U;',
		'',
		f'\tinline constexpr {name}_key {upper}_KEYS[] = {{',
		*['\t\t{' + ', '.join(key) + '},' for key in keys],
		'\t};',
		'',
		f'\tinline constexpr {name}_vector {upper}_VECTORS[] = {{',
		*['\t\t{' + ', '.join(row) + '},' for row in rows],
		'\t};',
		'',
		'} // namespace tls_test',
		'',
		f'#endif // ca_tests_tls_vectors_{name}_hpp',
		'',
	]
	path = os.path.join(TESTS, f'vectors_{name}.hpp')
	with open(path, 'w', encoding='ascii') as f:
		f.write('\n'.join(lines))
	print(f'gen_crypto_vectors: {os.path.relpath(path, cleanup.REPO)}: {len(rows)} vectors, {len(keys)} keys', file=sys.stderr)


def x509():
	"""Certificates are written once each; a case names its own by their places."""
	def der(pem):
		return base64.b64decode(''.join(line for line in pem.strip().splitlines() if not line.startswith('-----'))).hex()

	differs = {name for names in LIMBO_DIFFERS.values() for name in names}
	seen = set()
	certificates = []
	places = {}
	rows = []

	def place(pem):
		hexed = der(pem)
		if hexed not in places:
			places[hexed] = len(certificates)
			certificates.append(hexed)
		return places[hexed]

	sampled = 0
	for case in json.loads(fetch(LIMBO, 'limbo.json'))['testcases']:
		name = case.get('expected_peer_name')
		usual = not case.get('key_usage') and case.get('max_chain_depth') is None and not case.get('crls') and case.get('extended_key_usage') in ([], ['serverAuth'])
		if case['validation_kind'] != 'SERVER' or not name or not usual:
			continue
		if any(len(pem) > LIMBO_LARGEST for pem in [case['peer_certificate']] + case['untrusted_intermediates'] + case['trusted_certs']):
			continue
		if case['id'].startswith('bettertls::'):
			sampled += 1
			if sampled % 40 != 0:
				continue
		at = case.get('validation_time')
		at = int(datetime.datetime.fromisoformat(at.replace('Z', '+00:00')).timestamp()) if at else LIMBO_TIME
		chain = [place(case['peer_certificate'])] + [place(pem) for pem in case['untrusted_intermediates']]
		trusted = [place(pem) for pem in case['trusted_certs']]
		seen.add(case['id'])
		rows.append((text(case['id']), text(name['value']), f'{at}L', flag(case['expected_result'] == 'SUCCESS'), flag(case['id'] in differs), chain, trusted))
	assert differs <= seen, differs - seen
	numbers = []
	lines = [
		f'// Generated by tooling/gen_crypto_vectors.py from C2SP/x509-limbo, limbo.json at {LIMBO_COMMIT}; do not edit.',
		'#ifndef ca_tests_tls_vectors_x509_hpp',
		'#define ca_tests_tls_vectors_x509_hpp',
		'',
		'namespace tls_test {',
		'',
		'\t/* limbo\'s name of a case, the server\'s name, the time in seconds since 1970, whether limbo has',
		'\t   the chain good, and whether ca says otherwise (tooling/gen_crypto_vectors.py says why). Then',
		'\t   where in X509_PLACES its certificates are named, by their places in X509_CERTIFICATES: sent',
		'\t   of them the chain, the server\'s first, then trusted of them the roots. */',
		'\tstruct x509_vector final {',
		'\t\t\tconst char* id;',
		'\t\t\tconst char* name;',
		'\t\t\tlong at;',
		'\t\t\tbool valid;',
		'\t\t\tbool differs;',
		'\t\t\tint first;',
		'\t\t\tint sent;',
		'\t\t\tint trusted;',
		'\t};',
		'',
		'\tinline constexpr const char* X509_CERTIFICATES[] = {',
		*[f'\t\t"{hexed}",' for hexed in certificates],
		'\t};',
		'',
		'\tinline constexpr x509_vector X509_VECTORS[] = {',
	]
	for name, host, at, valid, other, chain, trusted in rows:
		lines.append('\t\t{' + ', '.join((name, host, at, valid, other, str(len(numbers)), str(len(chain)), str(len(trusted)))) + '},')
		numbers += chain + trusted
	lines += ['\t};', '', '\tinline constexpr unsigned short X509_PLACES[] = {']
	lines += ['\t\t' + ', '.join(map(str, numbers[i:i + 24])) + ',' for i in range(0, len(numbers), 24)]
	lines += [
		'\t};',
		'',
		f'\tinline constexpr unsigned long X509_LONGEST = {max(len(hexed) for hexed in certificates) // 2}U;',
		'',
		'} // namespace tls_test',
		'',
		'#endif // ca_tests_tls_vectors_x509_hpp',
		'',
	]
	assert len(certificates) < 65536
	path = os.path.join(TESTS, 'vectors_x509.hpp')
	with open(path, 'w', encoding='ascii') as f:
		f.write('\n'.join(lines))
	print(f'gen_crypto_vectors: {os.path.relpath(path, cleanup.REPO)}: {len(rows)} cases, {len(certificates)} certificates', file=sys.stderr)


def main():
	ap = argparse.ArgumentParser(description=__doc__.split('\n')[0])
	cleanup.add_arguments(ap)
	opts = ap.parse_args()
	if opts.clean or opts.fclean:
		return cleanup.run(opts, 'gen_crypto_vectors', cleanup.bytecode() + [CACHE], OUTPUTS, [CACHE])
	for bits in (256, 384, 512):
		sha(bits)
	sealed('chacha20_poly1305', 'chacha20_poly1305_test.json', 256)
	sealed('aes128_gcm', 'aes_gcm_test.json', 128, nist_gcm(), '; NIST CAVP, gcmtestvectors.zip (gcmEncryptExtIV128.rsp, gcmDecrypt128.rsp)')
	x25519()
	p256()
	signed('ecdsa_p256', 'ecdsa_secp256r1_sha256_test.json', lambda group: group['publicKey']['uncompressed'])
	signed('ecdsa_p384', 'ecdsa_secp384r1_sha384_test.json', lambda group: group['publicKey']['uncompressed'])
	signed('ed25519', 'ed25519_test.json', lambda group: group['publicKey']['pk'], True)
	x509()
	rsa('rsa_pss', [(f'rsa_pss_{bits}_sha256_mgf1_32_test.json', 0) for bits in (2048, 3072, 4096)])
	rsa('rsa_pkcs1', [(f'rsa_signature_{bits}_sha{size}_test.json', number) for number, size in enumerate((256, 384, 512)) for bits in (2048, 3072, 4096)])
	return 0


if __name__ == '__main__':
	sys.exit(main())
