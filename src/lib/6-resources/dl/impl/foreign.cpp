#include "1-primitives/config/architecture.hpp"
#include "1-primitives/config/platform.hpp"
#include "1-primitives/debug/trap.hpp"
#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/memory/fill_bytes.hpp"
#include "1-primitives/utility/move.hpp"
#include "1-primitives/utility/offset_of.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/elf/auxiliary_entry.hpp"
#include "3-system/elf/dynamic_entry.hpp"
#include "3-system/elf/file_header.hpp"
#include "3-system/elf/program_header.hpp"
#include "3-system/elf/relocation.hpp"
#include "3-system/elf/symbol.hpp"
#include "3-system/environment/environ.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/pread.hpp"
#include "3-system/memory/mmap_anonymous.hpp"
#include "3-system/memory/mmap_anonymous_fixed.hpp"
#include "3-system/memory/mmap_file_fixed.hpp"
#include "3-system/memory/mprotect.hpp"
#include "3-system/memory/munmap.hpp"
#include "3-system/memory/page_size.hpp"
#include "3-system/memory/protection.hpp"
#include "3-system/process/mask_change.hpp"
#include "3-system/process/signal_set.hpp"
#include "3-system/process/sigprocmask.hpp"
#include "3-system/sync/mutex.hpp"
#include "3-system/syscall/auxiliary.hpp"
#include "3-system/syscall/syscalls.hpp"
#include "3-system/thread/thread_key_create.hpp"
#include "3-system/thread/thread_key_set.hpp"
#include "5-collections/string/str.hpp"
#include "5-collections/trace/context.hpp"
#include "5-collections/trace/report.hpp"
#include "6-resources/dl/foreign_call.hpp"
#include "6-resources/dl/impl/foreign.hpp"
#include "6-resources/fs/descriptor.hpp"


/* The host's own dlopen family, in a program libc started; null in one linked without libc
   (weak), where they are found through the host's loader instead. */
extern "C" [[gnu::weak]] auto dlopen(const char* name, int flags) noexcept -> void*; // ns-leak: ignore
extern "C" [[gnu::weak]] auto dlsym(void* handle, const char* name) noexcept -> void*; // ns-leak: ignore
extern "C" [[gnu::weak]] auto dlclose(void* handle) noexcept -> int; // ns-leak: ignore
extern "C" [[gnu::weak]] auto dlerror(void) noexcept -> char*; // ns-leak: ignore

namespace {

	using open_function  = void* (*)(const char*, int) noexcept;
	using find_function  = void* (*)(void*, const char*) noexcept;
	using close_function = int (*)(void*) noexcept;
	using error_function = char* (*)(void) noexcept;

	/* glibc's RTLD_NOW and RTLD_GLOBAL; RTLD_LOCAL is 0. */
	constexpr int BIND_NOW    = 0x2;
	constexpr int BIND_GLOBAL = 0x100;

	/* The dlopen family in use: the process's own, or the host loader's once it has started. */
	constinit open_function  host_open  = nullptr;
	constinit find_function  host_find  = nullptr;
	constinit close_function host_close = nullptr;
	constinit error_function host_error = nullptr;

	[[nodiscard]] auto open_failure(const ca::sv::str name) noexcept -> ca::failure<ca::report<>> {

		const char* const text = ca::dl::foreign_call(host_error);
		const ca::sv::str why{text != nullptr ? text : "unknown error"};
		const ca::error error = why.contains(ca::sv::str{"No such file"}) ? ca::errc::no_entry : ca::errc::invalid_argument;
		if (why.contains(name))
			return ca::context(error, "{}", why);
		return ca::context(error, "{}: {}", name, why);
	}

} // namespace


#if ca_platform(linux) && ca_architecture(x86_64)

/* Loading a library that needs the host's libc takes the host's dynamic loader: libc.so.6 only
   works in a process ld.so itself set up (its private state in _rtld_global, the thread control
   block it lays out at %fs, the list of objects its own dlopen, dl_iterate_phdr and the
   unwinder walk). So a program started by ca's runtime starts ld.so once, the way the kernel
   starts it for a dynamic program:

   1. ld.so's load segments are mapped from its file (LOADERS).
   2. A main program is made up in memory, the stub: an ELF header, five program headers
      (PT_PHDR, PT_INTERP, PT_LOAD, PT_DYNAMIC, PT_GNU_STACK) and a dynamic section that needs
      libc.so.6 and has four R_X86_64_GLOB_DAT relocations, for dlopen, dlsym, dlclose and
      dlerror, weak. ld.so never maps a main program, it reads what AT_PHDR points at, so the
      stub needs no file and no compiler.
   3. A stack is laid out as the kernel leaves one: argc, argv, envp and an auxiliary vector,
      the process's own but for AT_PHDR, AT_PHENT, AT_PHNUM (the stub's), AT_BASE (where ld.so
      is) and AT_ENTRY: ca_dl_foreign_landed.
   4. ca_dl_foreign_start keeps the callee-saved registers and jumps to ld.so's entry on that
      stack. ld.so relocates itself, loads libc.so.6, binds the stub's four symbols, gives the
      thread glibc's control block (arch_prctl), runs libc's initializers and jumps to the main
      program's entry: ca_dl_foreign_landed, which keeps glibc's thread pointer and _dl_fini,
      puts ca's thread pointer back and returns as ca_dl_foreign_start's return.

   The stack and the stub stay mapped for good: libc keeps pointers to argv, the environment
   and the auxiliary vector, and ld.so to the stub. From then on the thread has two thread
   pointers, and foreign_trampoline switches between them around each call: wrfsbase where the
   kernel allows it (AT_HWCAP2), arch_prctl elsewhere. Signals are blocked from before the
   switch until after the switch back, start included.

   What the kernel records per thread and glibc's start replaces: the address cleared at the
   thread's exit (set_tid_address), which a ca thread's join waits on, is read before and set
   back after; the robust futex list and the rseq area stay glibc's, ca uses neither. */

namespace ca {

	namespace dl {

		namespace impl {

			/* @DOC What the assembly below and the functions here share; the offsets are spelled
			   in the assembly. _mode is 0 until the host's loader has started. */
			struct foreign_state final {

					using self = ca::dl::impl::foreign_state;

					ca::u64 _mode;
					ca::u64 _own_pointer;
					ca::u64 _foreign_pointer;
					ca::u64 _target;
					ca::u64 _return;
					ca::u64 _finalizer;
					ca::u64 _stack;
					ca::u64 _scratch[4];

			}; // struct foreign_state

		} // namespace impl

	} // namespace dl

} // namespace ca

asm(".local ca_dl_foreign_state\n" // norm: ignore
	".comm ca_dl_foreign_state, 88, 8\n"
	".text\n"
	".p2align 4\n"
	".globl _ZN2ca2dl4impl18foreign_trampolineEv\n"
	".type _ZN2ca2dl4impl18foreign_trampolineEv, @function\n"
	"_ZN2ca2dl4impl18foreign_trampolineEv:\n"
	"\tpopq ca_dl_foreign_state+32(%rip)\n"
	"\tcmpq $1, ca_dl_foreign_state(%rip)\n"
	"\tjne 1f\n"
	"\tmovq ca_dl_foreign_state+16(%rip), %r11\n"
	"\twrfsbase %r11\n"
	"\tcallq *ca_dl_foreign_state+24(%rip)\n"
	"\tmovq ca_dl_foreign_state+8(%rip), %r11\n"
	"\twrfsbase %r11\n"
	"\tpushq ca_dl_foreign_state+32(%rip)\n"
	"\tret\n"
	"1:\n"
	"\tmovq %rdi, ca_dl_foreign_state+56(%rip)\n"
	"\tmovq %rsi, ca_dl_foreign_state+64(%rip)\n"
	"\tmovq %rax, ca_dl_foreign_state+72(%rip)\n"
	"\tmovq %rcx, ca_dl_foreign_state+80(%rip)\n"
	"\tmovl $158, %eax\n"
	"\tmovl $0x1002, %edi\n"
	"\tmovq ca_dl_foreign_state+16(%rip), %rsi\n"
	"\tsyscall\n"
	"\tmovq ca_dl_foreign_state+56(%rip), %rdi\n"
	"\tmovq ca_dl_foreign_state+64(%rip), %rsi\n"
	"\tmovq ca_dl_foreign_state+72(%rip), %rax\n"
	"\tmovq ca_dl_foreign_state+80(%rip), %rcx\n"
	"\tcallq *ca_dl_foreign_state+24(%rip)\n"
	"\tmovq %rax, ca_dl_foreign_state+72(%rip)\n"
	"\tmovl $158, %eax\n"
	"\tmovl $0x1002, %edi\n"
	"\tmovq ca_dl_foreign_state+8(%rip), %rsi\n"
	"\tsyscall\n"
	"\tmovq ca_dl_foreign_state+72(%rip), %rax\n"
	"\tpushq ca_dl_foreign_state+32(%rip)\n"
	"\tret\n"
	".size _ZN2ca2dl4impl18foreign_trampolineEv, .-_ZN2ca2dl4impl18foreign_trampolineEv\n"
	".p2align 4\n"
	"ca_dl_foreign_start:\n"
	"\tpushq %rbp\n"
	"\tpushq %rbx\n"
	"\tpushq %r12\n"
	"\tpushq %r13\n"
	"\tpushq %r14\n"
	"\tpushq %r15\n"
	"\tmovq %rsp, ca_dl_foreign_state+48(%rip)\n"
	"\tmovq %rsi, %rsp\n"
	"\txorl %edx, %edx\n"
	"\txorl %ebp, %ebp\n"
	"\tjmpq *%rdi\n"
	".p2align 4\n"
	"ca_dl_foreign_landed:\n"
	"\tmovq %rdx, ca_dl_foreign_state+40(%rip)\n"
	"\tmovq %fs:0, %rax\n"
	"\tmovq %rax, ca_dl_foreign_state+16(%rip)\n"
	"\tmovl $158, %eax\n"
	"\tmovl $0x1002, %edi\n"
	"\tmovq ca_dl_foreign_state+8(%rip), %rsi\n"
	"\tsyscall\n"
	"\tmovq ca_dl_foreign_state+48(%rip), %rsp\n"
	"\tpopq %r15\n"
	"\tpopq %r14\n"
	"\tpopq %r13\n"
	"\tpopq %r12\n"
	"\tpopq %rbx\n"
	"\tpopq %rbp\n"
	"\tret\n");

extern "C" [[gnu::visibility("hidden")]] ca::dl::impl::foreign_state ca_dl_foreign_state; // ns-leak: ignore
extern "C" [[gnu::visibility("hidden")]] auto ca_dl_foreign_start(ca::u64 entry, ca::u64 stack) noexcept -> void; // ns-leak: ignore
extern "C" [[gnu::visibility("hidden")]] auto ca_dl_foreign_landed(void) noexcept -> void; // ns-leak: ignore
extern "C" auto atexit(void (*function)(void)) noexcept -> int; // ns-leak: ignore

static_assert(sizeof(ca::dl::impl::foreign_state) == 88U);
static_assert(ca_offset_of(ca::dl::impl::foreign_state, _own_pointer) == 8U);
static_assert(ca_offset_of(ca::dl::impl::foreign_state, _foreign_pointer) == 16U);
static_assert(ca_offset_of(ca::dl::impl::foreign_state, _target) == 24U);
static_assert(ca_offset_of(ca::dl::impl::foreign_state, _return) == 32U);
static_assert(ca_offset_of(ca::dl::impl::foreign_state, _finalizer) == 40U);
static_assert(ca_offset_of(ca::dl::impl::foreign_state, _stack) == 48U);
static_assert(ca_offset_of(ca::dl::impl::foreign_state, _scratch) == 56U);

namespace {

	constexpr ca::u64 MODE_FSGSBASE = 1U;
	constexpr ca::u64 MODE_SYSCALL  = 2U;

	constexpr ca::u64 HWCAP2_FSGSBASE = 0x2U;
	constexpr ca::u64 PR_GET_TID_ADDRESS = 40U;
	constexpr int SIG_SETMASK = 2;

	/* Every signal but 32 and 33, glibc's own (thread cancellation, setuid across threads):
	   a thread with them blocked would stall both. */
	constexpr ca::u64 BLOCKED = ~((ca::u64{1U} << 31U) | (ca::u64{1U} << 32U));

	constexpr ca::usz STACK_SIZE = ca::usz{1U} << 20U;

	constexpr ca::sv::str LOADERS[] = {
		"/lib64/ld-linux-x86-64.so.2",
		"/lib/ld-linux-x86-64.so.2",
		"/lib/x86_64-linux-gnu/ld-linux-x86-64.so.2",
		"/usr/lib64/ld-linux-x86-64.so.2",
		"/usr/lib/ld-linux-x86-64.so.2",
	};

	constexpr char STRINGS[] = "\0libc.so.6\0dlopen\0dlsym\0dlclose\0dlerror";
	constexpr ca::u32 NAMES[] = {11U, 18U, 24U, 32U};
	constexpr ca::usz SYMBOLS = 4U;
	constexpr ca::usz SEGMENTS = 5U;
	constexpr ca::usz MAXIMUM_LOADER_SEGMENTS = 32U;

	/* The main program handed to the host's loader, one page. */
	struct stub final {

			using self = stub;

			ca::elf::file_header _header;
			ca::elf::program_header _segments[SEGMENTS];
			ca::elf::dynamic_entry _dynamic[11];
			ca::elf::symbol _symbols[SYMBOLS + 1U];
			ca::elf::relocation _relocations[SYMBOLS];
			ca::u32 _hash[2U + 1U + SYMBOLS + 1U];
			ca::u64 _slots[SYMBOLS];
			char _strings[sizeof(STRINGS)];
			char _interpreter[64];

	}; // struct stub

	static_assert(sizeof(stub) <= 4096U);

	constinit ca::mutex start_lock{};

	/* The dl::foreign_section objects open, on the one thread that may open them, and the
	   signal mask the first one found. */
	constinit ca::usz sections = 0U;
	constinit ca::u64 section_mask = 0U;

	/* Why the host's loader did not start, kept: it is only ever tried once. */
	constinit ca::error start_error{};
	constinit ca::sv::str start_reason{};

	[[nodiscard]] auto thread_pointer(void) noexcept -> ca::u64 {

		ca::u64 pointer = 0U;
		asm("movq %%fs:0, %0" : "=r"(pointer));
		return pointer;
	}

	auto page_floor(const ca::u64 value, const ca::u64 page) noexcept -> ca::u64 {
		return value & ~(page - 1U);
	}

	auto page_ceiling(const ca::u64 value, const ca::u64 page) noexcept -> ca::u64 {
		return (value + page - 1U) & ~(page - 1U);
	}

	auto region(const ca::u64 begin, const ca::u64 end) noexcept -> ca::span<ca::byte> {
		return ca::span<ca::byte>{reinterpret_cast<ca::byte*>(begin), static_cast<ca::usz>(end - begin)};
	}

	[[nodiscard]] auto read_exact(const int fd, const ca::span<ca::byte> into, const ca::u64 offset) noexcept -> bool {

		ca::usz done = 0U;
		while (done < into.size()) {
			const auto read = ca::sys::pread(fd, ca::span<ca::byte>{into.data() + done, into.size() - done}, offset + done);
			if (!read || *read == 0U)
				return false;
			done += *read;
		}
		return true;
	}

	/* Where the host's loader was mapped. */
	struct loader final {

			using self = loader;

			ca::u64 _bias;
			ca::u64 _entry;
			ca::span<ca::byte> _mapping;

	}; // struct loader

	/* The load segments of the loader open at fd, mapped as the kernel maps an interpreter;
	   none when it is not an x86-64 shared object or a mapping fails. */
	[[nodiscard]] auto map_loader(const int fd) noexcept -> ca::optional<loader> {

		ca::elf::file_header header{};
		ca::elf::program_header segments[MAXIMUM_LOADER_SEGMENTS] = {};
		if (!read_exact(fd, ca::span<ca::byte>{reinterpret_cast<ca::byte*>(&header), sizeof(header)}, 0U)
		 || !header.is_elf64() || header._machine != ca::elf::machines::x86_64 || header._type != ca::elf::file_types::shared
		 || header._segment_count == 0U || header._segment_count > MAXIMUM_LOADER_SEGMENTS
		 || !read_exact(fd, ca::span<ca::byte>{reinterpret_cast<ca::byte*>(segments), header._segment_count * sizeof(ca::elf::program_header)}, header._segments_offset))
			return ca::optional<loader>{};
		const ca::u64 page = ca::sys::page_size();
		ca::u64 low = ~ca::u64{0U};
		ca::u64 high = 0U;
		for (ca::usz i = 0U; i < header._segment_count; ++i) {
			const ca::elf::program_header& segment = segments[i];
			if (segment._type != ca::elf::segment_types::load || segment._memory_size == 0U)
				continue;
			if (segment._file_size > segment._memory_size || segment._address + segment._memory_size < segment._address
			 || (segment._address - segment._offset) % page != 0U)
				return ca::optional<loader>{};
			if (segment._address < low)
				low = segment._address;
			if (segment._address + segment._memory_size > high)
				high = segment._address + segment._memory_size;
		}
		if (high == 0U)
			return ca::optional<loader>{};
		 low = page_floor(low, page);
		high = page_ceiling(high, page);
		const auto reserved = ca::sys::mmap_anonymous(static_cast<ca::usz>(high - low), ca::sys::protection::none);
		if (!reserved)
			return ca::optional<loader>{};
		const ca::u64 bias = reinterpret_cast<ca::u64>(reserved->data()) - low;
		bool mapped = true;
		for (ca::usz i = 0U; i < header._segment_count && mapped; ++i) {
			const ca::elf::program_header& segment = segments[i];
			if (segment._type != ca::elf::segment_types::load || segment._memory_size == 0U)
				continue;
			int protection = ca::sys::protection::none;
			if ((segment._flags & ca::elf::segment_flags::read) != 0U)
				protection |= ca::sys::protection::read;
			if ((segment._flags & ca::elf::segment_flags::write) != 0U)
				protection |= ca::sys::protection::write;
			if ((segment._flags & ca::elf::segment_flags::execute) != 0U)
				protection |= ca::sys::protection::execute;
			const ca::u64 begin = bias + page_floor(segment._address, page);
			const ca::u64 data_end = bias + segment._address + segment._file_size;
			const ca::u64 end = page_ceiling(bias + segment._address + segment._memory_size, page);
			ca::u64 zeroes = begin;
			if (segment._file_size != 0U) {
				zeroes = page_ceiling(data_end, page);
				mapped = static_cast<bool>(ca::sys::mmap_file_fixed(region(begin, zeroes), fd, page_floor(segment._offset, page), protection));
				if (mapped && segment._memory_size > segment._file_size && data_end < zeroes) {
					if ((protection & ca::sys::protection::write) != 0)
						ca::fill_bytes(reinterpret_cast<void*>(data_end), 0U, static_cast<ca::usz>(zeroes - data_end));
					else
						mapped = false;
				}
			}
			if (mapped && end > zeroes)
				mapped = static_cast<bool>(ca::sys::mmap_anonymous_fixed(region(zeroes, end), protection));
		}
		if (!mapped) {
			static_cast<void>(ca::sys::munmap(*reserved));
			return ca::optional<loader>{};
		}
		return ca::optional<loader>{loader{bias, bias + header._entry, *reserved}};
	}

	/* The stub at page, a zeroed writable page, for the loader at path. */
	auto write_stub(stub& s, const ca::sv::str path) noexcept -> void {

		constexpr ca::u8 IDENTITY[] = {0x7FU, 'E', 'L', 'F', ca::elf::identity::class_64, ca::elf::identity::little_endian, ca::elf::identity::current};
		ca::copy_bytes(s._header._identity, IDENTITY, sizeof(IDENTITY));
		           s._header._type = ca::elf::file_types::shared;
		        s._header._machine = ca::elf::machines::x86_64;
		        s._header._version = 1U;
		s._header._segments_offset = ca_offset_of(stub, _segments);
		    s._header._header_size = sizeof(ca::elf::file_header);
		   s._header._segment_size = sizeof(ca::elf::program_header);
		  s._header._segment_count = SEGMENTS;

		constexpr ca::u32 READ = ca::elf::segment_flags::read;
		constexpr ca::u32 READ_WRITE = ca::elf::segment_flags::read | ca::elf::segment_flags::write;
		const auto segment = [](const ca::u32 type, const ca::u32 flags, const ca::u64 offset, const ca::u64 size, const ca::u64 align) noexcept -> ca::elf::program_header {
			return ca::elf::program_header{type, flags, offset, offset, offset, size, size, align};
		};
		s._segments[0] = segment(ca::elf::segment_types::program_headers, READ, ca_offset_of(stub, _segments), sizeof(s._segments), 8U);
		s._segments[1] = segment(ca::elf::segment_types::interpreter, READ, ca_offset_of(stub, _interpreter), path.size() + 1U, 1U);
		s._segments[2] = segment(ca::elf::segment_types::load, READ_WRITE, 0U, 4096U, 4096U);
		s._segments[3] = segment(ca::elf::segment_types::dynamic, READ_WRITE, ca_offset_of(stub, _dynamic), sizeof(s._dynamic), 8U);
		s._segments[4] = segment(ca::elf::segment_types::gnu_stack, READ_WRITE, 0U, 0U, 16U);

		 s._dynamic[0] = ca::elf::dynamic_entry{ca::elf::dynamic_tags::needed, 1U};
		 s._dynamic[1] = ca::elf::dynamic_entry{ca::elf::dynamic_tags::hash, ca_offset_of(stub, _hash)};
		 s._dynamic[2] = ca::elf::dynamic_entry{ca::elf::dynamic_tags::strings, ca_offset_of(stub, _strings)};
		 s._dynamic[3] = ca::elf::dynamic_entry{ca::elf::dynamic_tags::strings_size, sizeof(STRINGS)};
		 s._dynamic[4] = ca::elf::dynamic_entry{ca::elf::dynamic_tags::symbols, ca_offset_of(stub, _symbols)};
		 s._dynamic[5] = ca::elf::dynamic_entry{ca::elf::dynamic_tags::symbol_entry, sizeof(ca::elf::symbol)};
		 s._dynamic[6] = ca::elf::dynamic_entry{ca::elf::dynamic_tags::rela, ca_offset_of(stub, _relocations)};
		 s._dynamic[7] = ca::elf::dynamic_entry{ca::elf::dynamic_tags::rela_size, sizeof(s._relocations)};
		 s._dynamic[8] = ca::elf::dynamic_entry{ca::elf::dynamic_tags::rela_entry, sizeof(ca::elf::relocation)};
		 s._dynamic[9] = ca::elf::dynamic_entry{ca::elf::dynamic_tags::flags, ca::elf::dynamic_flags::bind_now};
		s._dynamic[10] = ca::elf::dynamic_entry{ca::elf::dynamic_tags::null, 0U};

		s._hash[0] = 1U;
		s._hash[1] = SYMBOLS + 1U;
		s._hash[2] = 1U;
		for (ca::usz i = 0U; i < SYMBOLS; ++i) {
			        s._symbols[i + 1U]._name = NAMES[i];
			        s._symbols[i + 1U]._info = static_cast<ca::u8>((ca::elf::symbol_bindings::weak << 4U) | ca::elf::symbol_types::function);
			   s._relocations[i]._offset = ca_offset_of(stub, _slots) + i * sizeof(ca::u64);
			     s._relocations[i]._info = (static_cast<ca::u64>(i + 1U) << 32U) | ca::elf::x86_64_relocations::global_data;
			          s._hash[3U + i + 1U] = i + 2U <= SYMBOLS ? static_cast<ca::u32>(i + 2U) : 0U;
		}
		ca::copy_bytes(s._strings, STRINGS, sizeof(STRINGS));
		ca::copy_bytes(s._interpreter, path.data(), path.size());
	}

	/* The stack the loader starts on, in block downwards from top: argc, argv, envp and the
	   auxiliary vector as the kernel lays them out. Returns the stack pointer; 0 when they do
	   not fit. */
	[[nodiscard]] auto write_stack(const ca::u64 bottom, const ca::u64 top, const stub& s, const loader& l) noexcept -> ca::u64 {

		const ca::elf::auxiliary_entry* const own = ca::syscall::impl::auxiliary_vector;
		char* const* const environment = ca::sys::environ();
		ca::usz variables = 0U;
		while (environment != nullptr && environment[variables] != nullptr)
			++variables;
		ca::usz entries = 0U;
		const char* name = "ca";
		for (const ca::elf::auxiliary_entry* entry = own; entry->_type != ca::elf::auxiliary_types::null; ++entry) {
			++entries;
			if (entry->_type == ca::elf::auxiliary_types::executable_name && entry->_value != 0U)
				name = reinterpret_cast<const char*>(entry->_value);
		}
		const ca::usz words = 1U + 2U + variables + 1U + 2U * (entries + 5U + 1U);
		if ((top - bottom) / sizeof(ca::u64) < words + 1U)
			return 0U;
		const ca::u64 pointer = (top - words * sizeof(ca::u64)) & ~ca::u64{15U};
		ca::u64* word = reinterpret_cast<ca::u64*>(pointer);
		*word++ = 1U;
		*word++ = reinterpret_cast<ca::u64>(name);
		*word++ = 0U;
		for (ca::usz i = 0U; i < variables; ++i)
			*word++ = reinterpret_cast<ca::u64>(environment[i]);
		*word++ = 0U;
		const auto put = [&word](const ca::u64 type, const ca::u64 value) noexcept -> void {
			*word++ = type;
			*word++ = value;
		};
		put(ca::elf::auxiliary_types::program_headers, reinterpret_cast<ca::u64>(s._segments));
		put(ca::elf::auxiliary_types::program_header_size, sizeof(ca::elf::program_header));
		put(ca::elf::auxiliary_types::program_header_count, SEGMENTS);
		put(ca::elf::auxiliary_types::interpreter_base, l._bias);
		put(ca::elf::auxiliary_types::entry, reinterpret_cast<ca::u64>(&ca_dl_foreign_landed));
		for (const ca::elf::auxiliary_entry* entry = own; entry->_type != ca::elf::auxiliary_types::null; ++entry) {
			if (entry->_type != ca::elf::auxiliary_types::program_headers && entry->_type != ca::elf::auxiliary_types::program_header_size
			 && entry->_type != ca::elf::auxiliary_types::program_header_count && entry->_type != ca::elf::auxiliary_types::interpreter_base
			 && entry->_type != ca::elf::auxiliary_types::entry)
				put(entry->_type, entry->_value);
		}
		put(ca::elf::auxiliary_types::null, 0U);
		return pointer;
	}

	auto fail_start(const ca::error error, const ca::sv::str reason) noexcept -> void {

		 start_error = error;
		start_reason = reason;
	}

	/* At the program's exit, on the thread that may call foreign code: what glibc's exit would
	   do for the libraries, their finalizers and the handlers they registered (_dl_fini), then
	   its streams flushed. */
	auto finish(void) noexcept -> void {

		if (ca_dl_foreign_state._mode == 0U || thread_pointer() != ca_dl_foreign_state._own_pointer)
			return;
		if (ca_dl_foreign_state._finalizer != 0U)
			ca::dl::foreign_call(reinterpret_cast<void (*)(void) noexcept>(ca_dl_foreign_state._finalizer));
		const auto flush = reinterpret_cast<int (*)(void*) noexcept>(ca::dl::foreign_call(host_find, nullptr, "fflush"));
		if (flush != nullptr)
			static_cast<void>(ca::dl::foreign_call(flush, nullptr));
	}

	/* At the end of the thread foreign code ran on, when it is not the main one: no thread may
	   call foreign code any more, not even one whose thread pointer lands where its was. */
	auto retire(void*) noexcept -> void {
		ca_dl_foreign_state._own_pointer = 0U;
	}

	/* Starts the host's loader on the calling thread, which becomes the one foreign code runs
	   on; under start_lock, once. */
	auto start(void) noexcept -> void {

		ca::optional<loader> l{};
		ca::sv::str path{};
		for (const ca::sv::str candidate : LOADERS) {
			auto file = ca::fs::descriptor::open(candidate.data(), ca::fs::readable | ca::fs::cloexec);
			if (!file)
				continue;
			   l = map_loader(file->native());
			path = candidate;
			static_cast<void>(file->cleanup());
			if (l)
				break;
		}
		if (!l)
			return fail_start(ca::errc::no_entry, "no dynamic loader of the host (ld-linux-x86-64.so.2) could be mapped");

		const ca::u64 page = ca::sys::page_size();
		ca::u64 exit_word = 0U;
		const bool known = static_cast<bool>(ca::syscall::prctl(PR_GET_TID_ADDRESS, &exit_word, 0, 0, 0));
		const auto process = ca::syscall::getpid();
		const auto thread = ca::syscall::gettid();
		if (!known && (!process || !thread || *process != *thread)) {
			static_cast<void>(ca::sys::munmap(l->_mapping));
			return fail_start(ca::errc::not_supported, "the host's loader can only start on the main thread here (no PR_GET_TID_ADDRESS)");
		}

		const ca::usz size = static_cast<ca::usz>(page + STACK_SIZE + page_ceiling(sizeof(stub), page));
		const auto ground = ca::sys::mmap_anonymous(size, ca::sys::protection::read | ca::sys::protection::write);
		if (!ground || !ca::sys::mprotect(ca::span<ca::byte>{ground->data(), static_cast<ca::usz>(page)}, ca::sys::protection::none)) {
			if (ground)
				static_cast<void>(ca::sys::munmap(*ground));
			static_cast<void>(ca::sys::munmap(l->_mapping));
			return fail_start(ca::errc::out_of_memory, "no memory for the host loader's stack");
		}
		const ca::u64 bottom = reinterpret_cast<ca::u64>(ground->data()) + page;
		const ca::u64 top = bottom + STACK_SIZE;
		stub& s = *reinterpret_cast<stub*>(top);
		write_stub(s, path);
		const ca::u64 stack = write_stack(bottom + STACK_SIZE / 2U, top, s, *l);
		if (stack == 0U) {
			static_cast<void>(ca::sys::munmap(*ground));
			static_cast<void>(ca::sys::munmap(l->_mapping));
			return fail_start(ca::errc::no_space, "the environment does not fit the host loader's stack");
		}

		ca::sys::signal_set all{};
		for (int signal = 1; signal <= 64; ++signal)
			all.add(signal);
		const auto mask = ca::sys::sigprocmask(ca::sys::mask_change::replace, all);
		ca_dl_foreign_state._own_pointer = thread_pointer();
		ca_dl_foreign_start(l->_entry, stack);
		if (known)
			static_cast<void>(ca::syscall::set_tid_address(exit_word));
		if (mask)
			static_cast<void>(ca::sys::sigprocmask(ca::sys::mask_change::replace, *mask));

		if (s._slots[0] == 0U || s._slots[1] == 0U || s._slots[2] == 0U || s._slots[3] == 0U)
			return fail_start(ca::errc::not_supported, "the host's libc.so.6 has no dlopen (glibc older than 2.34)");
		 host_open = reinterpret_cast<open_function>(s._slots[0]);
		 host_find = reinterpret_cast<find_function>(s._slots[1]);
		host_close = reinterpret_cast<close_function>(s._slots[2]);
		host_error = reinterpret_cast<error_function>(s._slots[3]);
		const auto capabilities = ca::syscall::auxiliary(ca::elf::auxiliary_types::hardware_capabilities_2);
		ca_dl_foreign_state._mode = capabilities && (*capabilities & HWCAP2_FSGSBASE) != 0U ? MODE_FSGSBASE : MODE_SYSCALL;
		static_cast<void>(::atexit(&finish));
		const auto key = ca::sys::thread_key_create(&retire);
		if (key)
			static_cast<void>(ca::sys::thread_key_set(*key, &ca_dl_foreign_state));
	}

	/* The host's dlopen family ready for the calling thread, or why not. */
	[[nodiscard]] auto ready(void) noexcept -> ca::result<void, ca::report<>> {

		if (ca::dl::impl::foreign_direct()) {
			if (&::dlopen == nullptr || &::dlsym == nullptr || &::dlclose == nullptr || &::dlerror == nullptr)
				return ca::context(ca::errc::not_supported, "the program's libc has no dlopen");
			 host_open = &::dlopen;
			 host_find = &::dlsym;
			host_close = &::dlclose;
			host_error = &::dlerror;
			return ca::result<void, ca::report<>>{};
		}
		start_lock.lock();
		if (ca_dl_foreign_state._mode == 0U && start_error.ok())
			start();
		const ca::error error = start_error;
		const ca::sv::str reason = start_reason;
		start_lock.unlock();
		if (!error.ok())
			return ca::context(error, "{}", reason);
		if (thread_pointer() != ca_dl_foreign_state._own_pointer)
			return ca::context(ca::errc::not_permitted, "foreign libraries belong to the thread that loaded the first one{}",
			                   ca_dl_foreign_state._own_pointer == 0U ? ca::sv::str{", which has ended"} : ca::sv::str{});
		return ca::result<void, ca::report<>>{};
	}

} // namespace

[[nodiscard]] auto ca::dl::impl::foreign_callable(void) noexcept -> bool {
	return ca::dl::impl::foreign_direct() || (ca_dl_foreign_state._mode != 0U && thread_pointer() == ca_dl_foreign_state._own_pointer);
}

[[nodiscard]] auto ca::dl::impl::foreign_enter(void (*const target)(void)) noexcept -> ca::u64 {

	if (ca_dl_foreign_state._mode == 0U || thread_pointer() != ca_dl_foreign_state._own_pointer) [[unlikely]]
		ca::trap();
	ca::u64 mask = 0U;
	if (sections == 0U)
		static_cast<void>(ca::syscall::rt_sigprocmask(SIG_SETMASK, &BLOCKED, &mask, sizeof(mask)));
	ca_dl_foreign_state._target = reinterpret_cast<ca::u64>(target);
	return mask;
}

auto ca::dl::impl::foreign_leave(const ca::u64 mask) noexcept -> void {
	if (sections == 0U)
		static_cast<void>(ca::syscall::rt_sigprocmask(SIG_SETMASK, &mask, nullptr, sizeof(mask)));
}

auto ca::dl::impl::foreign_hold(void) noexcept -> void {

	if (ca::dl::impl::foreign_direct())
		return;
	if (ca_dl_foreign_state._mode == 0U || thread_pointer() != ca_dl_foreign_state._own_pointer) [[unlikely]]
		ca::trap();
	if (sections++ == 0U)
		static_cast<void>(ca::syscall::rt_sigprocmask(SIG_SETMASK, &BLOCKED, &section_mask, sizeof(section_mask)));
}

auto ca::dl::impl::foreign_release(void) noexcept -> void {

	if (ca::dl::impl::foreign_direct())
		return;
	if (ca_dl_foreign_state._mode == 0U || thread_pointer() != ca_dl_foreign_state._own_pointer || sections == 0U) [[unlikely]]
		ca::trap();
	if (--sections == 0U)
		static_cast<void>(ca::syscall::rt_sigprocmask(SIG_SETMASK, &section_mask, nullptr, sizeof(section_mask)));
}

#else

namespace {

	[[nodiscard]] auto ready(void) noexcept -> ca::result<void, ca::report<>> {
		return ca::context(ca::errc::not_supported, "foreign libraries are only loaded on linux x86-64");
	}

} // namespace

[[nodiscard]] auto ca::dl::impl::foreign_callable(void) noexcept -> bool {
	return true;
}

[[nodiscard]] auto ca::dl::impl::foreign_enter(void (*const)(void)) noexcept -> ca::u64 {
	ca::trap();
}

auto ca::dl::impl::foreign_leave(const ca::u64) noexcept -> void {
}

auto ca::dl::impl::foreign_hold(void) noexcept -> void {
}

auto ca::dl::impl::foreign_release(void) noexcept -> void {
}

auto ca::dl::impl::foreign_trampoline(void) noexcept -> void {
	ca::trap();
}

#endif

[[nodiscard]] auto ca::dl::impl::foreign_open(const ca::sv::str name, const bool global) noexcept -> ca::result<void*, ca::report<>> {

	auto usable = ready();
	if (!usable)
		return ca::context(ca::move(usable).error(), "loading {}", name);
	auto text = ca::str::make(name);
	if (!text)
		return ca::context(text.error(), "loading {}", name);
	void* const handle = ca::dl::foreign_call(host_open, text->c_str(), BIND_NOW | (global ? BIND_GLOBAL : 0));
	static_cast<void>(text->cleanup());
	if (handle == nullptr)
		return open_failure(name);
	return handle;
}

[[nodiscard]] auto ca::dl::impl::foreign_find(void* const handle, const ca::sv::str name) noexcept -> ca::optional<void*> {

	if (host_find == nullptr || !ca::dl::impl::foreign_callable())
		return ca::optional<void*>{};
	auto text = ca::str::make(name);
	if (!text)
		return ca::optional<void*>{};
	void* const found = ca::dl::foreign_call(host_find, handle, text->c_str());
	static_cast<void>(text->cleanup());
	return found != nullptr ? ca::optional<void*>{found} : ca::optional<void*>{};
}

[[nodiscard]] auto ca::dl::impl::foreign_close(void* const handle) noexcept -> ca::result<void> {

	if (host_close == nullptr)
		return ca::failure{ca::errc::invalid_argument};
	if (!ca::dl::impl::foreign_callable())
		return ca::failure{ca::errc::not_permitted};
	if (ca::dl::foreign_call(host_close, handle) != 0)
		return ca::failure{ca::errc::invalid_argument};
	return ca::result<void>{};
}
