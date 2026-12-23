// expect: exit 0
// UTF-8 names and exact bytes: no newline translation, no end-of-file character, 64-bit offsets.
#include "ca/error.hpp"
#include "ca/file.hpp"
#include "ca/fs.hpp"
#include "ca/random.hpp"
#include "ca/sv.hpp"

static constexpr int CREATE_NEW_FILE = ca::fs::access::READ_WRITE | ca::fs::create_t::OPEN_VALUE | ca::fs::exclusive_t::OPEN_VALUE;
static constexpr int APPEND = ca::fs::access::WRITE_ONLY | ca::fs::append_t::OPEN_VALUE;
static constexpr int TRUNCATE = ca::fs::access::WRITE_ONLY | ca::fs::truncate_t::OPEN_VALUE;
static constexpr char TEXT[] = "one\ntwo\r\n\x1a" "end";

static auto name(char (&path)[64], const char* const suffix, const ca::byte (&unique)[8]) noexcept -> void {

	char* at = path;
	for (const char* c = "caf\u00e9_"; *c != '\0'; ++c)
		*at++ = *c;
	for (const ca::byte b : unique)
		*at++ = static_cast<char>('a' + b % 26U);
	for (const char* c = suffix; *c != '\0'; ++c)
		*at++ = *c;
	*at = '\0';
}

auto main(void) -> int {

	ca::byte unique[8]{};
	if (!ca::sys::getentropy(ca::span<ca::byte>{unique}))
		return 1;
	char dir[64];
	char file[64];
	char moved[64];
	name(dir, "", unique);
	name(file, "/\u65e5\u672c.txt", unique);
	name(moved, "/\U0001f600.txt", unique);

	if (!ca::sys::mkdir(dir, 0777U))
		return 2;
	auto again = ca::sys::mkdir(dir, 0777U);
	if (again || again.error() != ca::errc::exists)
		return 3;
	auto status = ca::sys::stat(dir);
	if (!status || status->kind() != ca::sys::file_kind::directory)
		return 4;

	auto missing = ca::sys::open(file, ca::fs::access::READ_ONLY, 0U);
	if (missing || missing.error() != ca::errc::no_entry)
		return 5;
	auto fd = ca::sys::open(file, CREATE_NEW_FILE, 0666U);
	const ca::sv::str text{TEXT, sizeof(TEXT) - 1U};
	if (!fd || !ca::sys::write_all(*fd, text))
		return 6;
	auto taken = ca::sys::open(file, CREATE_NEW_FILE, 0666U);
	if (taken || taken.error() != ca::errc::exists)
		return 7;
	char back[32]{};
	auto rewound = ca::sys::seek(*fd, 0, ca::sys::seek_origin::start);
	auto got = ca::sys::read(*fd, ca::span<char>{back});
	if (!rewound || !got || ca::sv::str{back, *got} != text)
		return 8;
	auto end = ca::sys::read(*fd, ca::span<char>{back});
	if (!end || *end != 0U)
		return 9;

	auto appender = ca::sys::open(file, APPEND, 0U);
	if (!appender || !ca::sys::write_all(*appender, ca::sv::str{"+"}) || !ca::sys::write_all(*fd, ca::sv::str{"-"}))
		return 10;
	if (!ca::sys::write_all(*appender, ca::sv::str{"+"}) || !ca::sys::close(*appender))
		return 11;
	status = ca::sys::fstat(*fd);
	if (!status || status->size() != text.size() + 2U || status->kind() != ca::sys::file_kind::regular)
		return 12;

	if (!ca::sys::ftruncate(*fd, 5000000000U))
		return 13;
	auto far = ca::sys::seek(*fd, 0, ca::sys::seek_origin::end);
	status = ca::sys::stat(file);
	if (!far || *far != 5000000000 || !status || status->size() != 5000000000U || !ca::sys::close(*fd))
		return 14;
	auto closed = ca::sys::close(*fd);
	if (closed || closed.error() != ca::errc::bad_descriptor)
		return 15;

	auto emptied = ca::sys::open(file, TRUNCATE, 0U);
	if (!emptied || !ca::sys::close(*emptied))
		return 16;
	auto both = ca::sys::open(file, APPEND | ca::fs::truncate_t::OPEN_VALUE, 0U);
	if (!both || !ca::sys::write_all(*both, ca::sv::str{"x"}) || !ca::sys::close(*both))
		return 17;
	status = ca::sys::stat(file);
	if (!status || status->size() != 1U || !ca::sys::access(file, ca::sys::access_checks::read | ca::sys::access_checks::write))
		return 18;

	auto full = ca::sys::rmdir(dir);
	if (full || full.error() != ca::errc::not_empty)
		return 19;
	if (!ca::sys::rename(file, moved) || ca::sys::access(file, ca::sys::access_checks::exists))
		return 20;
	if (!ca::sys::unlink(moved) || !ca::sys::rmdir(dir))
		return 21;
	auto gone = ca::sys::stat(dir);
	return !gone && gone.error() == ca::errc::no_entry ? 0 : 22;
}
