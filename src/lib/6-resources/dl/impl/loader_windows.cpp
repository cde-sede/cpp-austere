#include "1-primitives/config/platform.hpp"

#if ca_platform(windows)

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u16.hpp"
#include "1-primitives/integers/u32.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/copy_bytes.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/borrowed_slice.hpp"
#include "2-vocabulary/failure.hpp"
#include "2-vocabulary/optional.hpp"
#include "2-vocabulary/result.hpp"
#include "2-vocabulary/span.hpp"
#include "2-vocabulary/sv/str.hpp"
#include "3-system/environment/getenv.hpp"
#include "3-system/error/errc.hpp"
#include "3-system/file/fstat.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/memory/mprotect.hpp"
#include "3-system/memory/page_size.hpp"
#include "3-system/memory/protection.hpp"
#include "3-system/pe/image.hpp"
#include "3-system/pe/impl/native.hpp"
#include "3-system/sync/mutex.hpp"
#include "4-lifecycle/unique.hpp"
#include "5-collections/array/dynamic_array.hpp"
#include "5-collections/string/str.hpp"
#include "5-collections/trace/context.hpp"
#include "5-collections/trace/report.hpp"
#include "6-resources/dl/host_symbol.hpp"
#include "6-resources/dl/impl/loader.hpp"
#include "6-resources/dl/impl/object.hpp"
#include "6-resources/dl/impl/thread_image.hpp"
#include "6-resources/fs/descriptor.hpp"


namespace {

	using object   = ca::dl::impl::object;
	using supplier = ca::dl::impl::supplier;

	/* DllMain's reasons. */
	constexpr ca::u32 DETACH_PROCESS = 0U;
	constexpr ca::u32 ATTACH_PROCESS = 1U;

	using entry_function  = int (*)(void*, ca::u32, void*);
	using notice_function = void (*)(void*, ca::u32, void*);

	constinit ca::mutex registry_lock{};
	constinit ca::dynamic_array<ca::unique<object>> registry{};

	/* The objects told of the threads that start and end, and the lock of that list alone: a
	   thread that starts holds the system's loader lock, which a load under registry_lock may
	   wait for. */
	constinit ca::mutex told_lock{};
	constinit object* told{nullptr};

	/* What one load call works on: the host's symbols, the running program, and the objects it
	   mapped, in the order it mapped them (breadth first from the root). */
	struct session final {

			using self = session;

			ca::borrowed_slice<const ca::dl::host_symbol> _host;
			ca::pe::image _program;
			ca::dynamic_array<object*> _fresh;

	}; // struct session


	// -- TEXT ---------------------------------------------------------------

	auto is_separator(const char c) noexcept -> bool {
		return c == '/' || c == '\\' || c == ':';
	}

	auto has_directory(const ca::sv::str text) noexcept -> bool {

		for (const char c : text) {
			if (is_separator(c))
				return true;
		}
		return false;
	}

	/* How much of path comes before its file name. */
	auto name_offset(const ca::sv::str path) noexcept -> ca::usz {

		ca::usz i = path.size();
		while (i > 0U && !is_separator(path.data()[i - 1U]))
			--i;
		return i;
	}

	auto folded(const char c) noexcept -> char {
		return c >= 'A' && c <= 'Z' ? static_cast<char>(c + ('a' - 'A')) : c;
	}

	auto same_name(const ca::sv::str a, const ca::sv::str b) noexcept -> bool {

		if (a.size() != b.size())
			return false;
		for (ca::usz i = 0U; i < a.size(); ++i) {
			if (folded(a.data()[i]) != folded(b.data()[i]))
				return false;
		}
		return true;
	}

	[[nodiscard]] auto path_in(const ca::sv::str directory, const ca::sv::str name) noexcept -> ca::result<ca::str> {

		auto path = ca::str::make(directory);
		if (!path)
			return path;
		auto appended = path->append(ca::sv::str{"\\"});
		if (appended)
			appended = path->append(name);
		if (!appended) {
			static_cast<void>(path->cleanup());
			return appended.propagate();
		}
		return path;
	}


	// -- REGISTRY -----------------------------------------------------------

	auto loaded_as(const ca::sv::str name) noexcept -> object* {

		for (ca::unique<object>& o : registry) {
			const ca::sv::str path = o->_path.view();
			const ca::usz at = name_offset(path);
			if (same_name(o->soname(), name) || same_name(ca::sv::str{path.data() + at, path.size() - at}, name))
				return o.get();
		}
		return nullptr;
	}

	auto loaded_from(const ca::u64 device, const ca::u64 inode) noexcept -> object* {

		for (ca::unique<object>& o : registry) {
			if (o->_device == device && o->_inode == inode)
				return o.get();
		}
		return nullptr;
	}

	/* A new object over mapping, whose path is taken. */
	[[nodiscard]] auto make_object(ca::str&& path, const ca::span<ca::byte> mapping, const ca::pe::image& image, const ca::u64 device, const ca::u64 inode, session& s) noexcept
	-> ca::result<object*, ca::report<>> {

		auto made = ca::unique<object>::make();
		ca::result<void> outcome{};
		if (!made)
			outcome = made.propagate();
		if (outcome)
			outcome = registry.reserve(registry.size() + 1U);
		if (outcome)
			outcome = s._fresh.reserve(s._fresh.size() + 1U);
		if (!outcome) {
			auto failed = ca::context(outcome.error(), "loading {}", path.view());
			if (made)
				static_cast<void>(made->cleanup());
			static_cast<void>(ca::pe::impl::unmap_file(mapping));
			static_cast<void>(path.cleanup());
			return failed;
		}
		object& o = **made;
		         o._path = ca::move(path);
		        o._image = image;
		      o._mapping = mapping;
		       o._device = device;
		        o._inode = inode;
		o._thread_blocks = nullptr;
		         o._next = nullptr;
		   o._references = 1U;
		      o._unwinds = false;
		    o._relocated = false;
		  o._initialized = false;
		static_cast<void>(registry.append(ca::move(*made)));
		static_cast<void>(s._fresh.append(&o));
		return ca::result<object*, ca::report<>>{&o};
	}

	/* The object of the file at path: one already loaded from it (one more reference), or a new
	   one; none when path is not a usable library, or the system's own, and explicit_path is false
	   (a search goes on), an error when it is true. */
	[[nodiscard]] auto acquire_file(ca::str&& path, const bool explicit_path, session& s) noexcept -> ca::result<object*, ca::report<>> {

		using outcome = ca::optional<ca::result<object*, ca::report<>>>;

		auto file = ca::fs::descriptor::open(path.c_str(), ca::fs::readable | ca::fs::cloexec);
		ca::error error = file ? ca::error{ca::errc::not_supported} : file.error();
		ca::sv::str why{file ? "not a PE32+ x86-64 DLL" : "cannot open"};
		if (file) {
			auto found = [&](void) noexcept -> outcome {
				auto status = ca::sys::fstat(file->native());
				if (!status) {
					error = status.error();
					  why = ca::sv::str{"cannot stat"};
					return outcome{};
				}
				if (object* const known = loaded_from(status->device(), status->inode())) {
					++known->_references;
					static_cast<void>(path.cleanup());
					return outcome{ca::result<object*, ca::report<>>{known}};
				}
				if (ca::pe::impl::is_system_file(file->native())) {
					why = ca::sv::str{"a library of the system, for dl::foreign_library"};
					return outcome{};
				}
				auto mapping = ca::pe::impl::map_file(file->native());
				if (!mapping) {
					if (mapping.error() != ca::errc::invalid_argument) {
						error = mapping.error();
						  why = ca::sv::str{"cannot map"};
					}
					return outcome{};
				}
				const auto image = ca::pe::image::at(*mapping);
				if (!image || image->headers()._machine != ca::pe::machines::x86_64 || (image->headers()._flags & ca::pe::image_flags::library) == 0U) {
					static_cast<void>(ca::pe::impl::unmap_file(*mapping));
					return outcome{};
				}
				return outcome{make_object(ca::move(path), *mapping, *image, status->device(), status->inode(), s)};
			}();
			static_cast<void>(file->cleanup());
			if (found)
				return ca::move(*found);
		}
		if (!explicit_path) {
			static_cast<void>(path.cleanup());
			return ca::result<object*, ca::report<>>{nullptr};
		}
		auto failed = ca::context(error, "{}: {}", path.view(), why);
		static_cast<void>(path.cleanup());
		return failed;
	}

	[[nodiscard]] auto acquire_in(const ca::sv::str directory, const ca::sv::str name, session& s) noexcept -> ca::result<object*, ca::report<>> {

		auto path = path_in(directory, name);
		if (!path)
			return ca::context(path.error(), "searching for {}", name);
		return acquire_file(ca::move(*path), false, s);
	}

	[[nodiscard]] auto acquire_beside_program(const ca::sv::str name, session& s) noexcept -> ca::result<object*, ca::report<>> {

		char directory[ca::pe::impl::DIRECTORY_CAPACITY];
		const auto size = ca::pe::impl::program_directory(directory);
		if (!size)
			return ca::context(size.error(), "searching for {}", name);
		return acquire_in(ca::sv::str{directory, *size}, name, s);
	}

	/* Empty entries of PATH are skipped: they would mean the current directory. */
	[[nodiscard]] auto acquire_in_path(const ca::sv::str name, session& s) noexcept -> ca::result<object*, ca::report<>> {

		const ca::sv::str list = ca::sys::getenv("PATH").value_or("");
		ca::usz begin = 0U;
		while (begin < list.size()) {
			ca::usz end = begin;
			while (end < list.size() && list.data()[end] != ';')
				++end;
			ca::sv::str directory{list.data() + begin, end - begin};
			begin = end + 1U;
			if (directory.size() >= 2U && directory.data()[0] == '"' && directory.data()[directory.size() - 1U] == '"')
				directory = ca::sv::str{directory.data() + 1U, directory.size() - 2U};
			if (directory.empty())
				continue;
			auto found = acquire_in(directory, name, s);
			if (!found || *found != nullptr)
				return found;
		}
		return ca::result<object*, ca::report<>>{nullptr};
	}

	/* The object a call of make asks for. */
	[[nodiscard]] auto acquire_root(const ca::sv::str name, session& s) noexcept -> ca::result<object*, ca::report<>> {

		if (has_directory(name)) {
			auto path = ca::str::make(name);
			if (!path)
				return ca::context(path.error(), "loading {}", name);
			return acquire_file(ca::move(*path), true, s);
		}
		if (object* const known = loaded_as(name)) {
			++known->_references;
			return ca::result<object*, ca::report<>>{known};
		}
		auto found = acquire_beside_program(name, s);
		if (found && *found == nullptr)
			found = acquire_in_path(name, s);
		if (found && *found == nullptr)
			return ca::context(ca::errc::no_entry, "{}: not found", name);
		return found;
	}


	// -- SUPPLIERS ----------------------------------------------------------

	auto supplier_named(const object& o, const ca::sv::str name) noexcept -> const supplier* {

		for (const supplier& known : o._suppliers) {
			if (same_name(known._name.view(), name))
				return &known;
		}
		return nullptr;
	}

	/* The library name, which o needs: ca's own under that name, else the one the process already
	   has, else the file next to o, next to the program, the system's, in PATH. Neither when there
	   is none. */
	[[nodiscard]] auto search_supplier(const object& o, const ca::str& name, supplier& found, session& s) noexcept -> ca::result<void, ca::report<>> {

		using step = ca::result<object*, ca::report<>>;

		if (object* const known = loaded_as(name.view())) {
			++known->_references;
			found._object = known;
			return {};
		}
		found._module = ca::pe::impl::loaded_module(name.c_str());
		if (found._module != nullptr)
			return {};
		const ca::usz directory = name_offset(o._path.view());
		step in = acquire_in(directory > 0U ? ca::sv::str{o._path.data(), directory - 1U} : ca::sv::str{"."}, name.view(), s);
		if (in && *in == nullptr)
			in = acquire_beside_program(name.view(), s);
		if (in && *in == nullptr) {
			found._module = ca::pe::impl::system_module(name.c_str());
			if (found._module != nullptr)
				return {};
			in = acquire_in_path(name.view(), s);
		}
		if (!in)
			return ca::failure{ca::move(in).error()};
		found._object = *in;
		return {};
	}

	auto drop_supplier(supplier& unused) noexcept -> void;

	/* Has o know its supplier name, when there is one. */
	[[nodiscard]] auto add_supplier(object& o, const ca::sv::str name, session& s) noexcept -> ca::result<void, ca::report<>> {

		if (supplier_named(o, name) != nullptr)
			return {};
		auto copy = ca::str::make(name);
		if (!copy)
			return ca::context(copy.error(), "loading {}", name);
		supplier found{ca::move(*copy), nullptr, nullptr};
		auto searched = search_supplier(o, found._name, found, s);
		if (!searched || (found._object == nullptr && found._module == nullptr)) {
			drop_supplier(found);
			return searched;
		}
		auto kept = o._suppliers.reserve(o._suppliers.size() + 1U);
		if (!kept) {
			drop_supplier(found);
			return ca::context(kept.error(), "loading {}", name);
		}
		static_cast<void>(o._suppliers.append(ca::move(found)));
		return {};
	}

	auto offered(const ca::sv::str name, const session& s) noexcept -> const ca::dl::host_symbol* {

		for (const ca::dl::host_symbol& symbol : s._host) {
			if (symbol._name == name)
				return &symbol;
		}
		return nullptr;
	}

	auto wanted(const object& o, const ca::pe::import_table& table) noexcept -> ca::borrowed_slice<const ca::u64> {
		return o._image.words(table._wanted != 0U ? table._wanted : table._slots);
	}

	/* The name an import asks for, after the 16-bit hint; empty for an ordinal. */
	auto wanted_name(const object& o, const ca::u64 import) noexcept -> ca::sv::str {
		return (import & ca::pe::import_table::BY_ORDINAL) == 0U ? o._image.string(import + sizeof(ca::u16)) : ca::sv::str{};
	}

	/* `library.name` or `library.#ordinal`: how long the library's name is. */
	auto forwarded_library(const ca::sv::str forwarder) noexcept -> ca::usz {

		ca::usz i = forwarder.size();
		while (i > 0U && forwarder.data()[i - 1U] != '.')
			--i;
		return i > 0U ? i - 1U : 0U;
	}

	[[nodiscard]] auto library_file(const ca::sv::str forwarder) noexcept -> ca::result<ca::str> {

		auto name = ca::str::make(ca::sv::str{forwarder.data(), forwarded_library(forwarder)});
		if (!name)
			return name;
		auto completed = name->append(ca::sv::str{".dll"});
		if (!completed) {
			static_cast<void>(name->cleanup());
			return completed.propagate();
		}
		return name;
	}

	/* The libraries o's exports stand for others of. One that cannot be had only fails what asks
	   for such an export. */
	[[nodiscard]] auto add_forwarded(object& o, session& s) noexcept -> ca::result<void, ca::report<>> {

		const auto bytes = o._image.directory(ca::pe::directories::exports);
		if (bytes.size() < sizeof(ca::pe::export_table))
			return {};
		const auto& table = *reinterpret_cast<const ca::pe::export_table*>(bytes.data());
		for (ca::u32 i = 0U; i < table._function_count; ++i) {
			const auto exported = o._image.find(table._first_ordinal + i);
			if (!exported || exported->_forwarder.empty())
				continue;
			auto name = library_file(exported->_forwarder);
			if (!name)
				return ca::context(name.error(), "loading {}", o._path.view());
			auto added = add_supplier(o, name->view(), s);
			static_cast<void>(name->cleanup());
			if (!added)
				static_cast<void>(added.error().cleanup());
		}
		return {};
	}

	/* Every library o needs for more than the host offers. */
	[[nodiscard]] auto add_suppliers(object& o, session& s) noexcept -> ca::result<void, ca::report<>> {

		for (const ca::pe::import_table& table : o._image.imports()) {
			bool needed = false;
			for (const ca::u64 import : wanted(o, table)) {
				const ca::sv::str name = wanted_name(o, import);
				needed = needed || name.empty() || offered(name, s) == nullptr;
			}
			if (!needed)
				continue;
			auto added = add_supplier(o, o._image.string(table._name), s);
			if (!added)
				return ca::context(ca::move(added).error(), "needed by {}", o._path.view());
		}
		return add_forwarded(o, s);
	}


	// -- SYMBOLS ------------------------------------------------------------

	[[nodiscard]] auto address_in(const object& o, const ca::pe::exported& exported, ca::u32 depth) noexcept -> void*;

	/* What the library from exports under name, or under ordinal without a name. */
	[[nodiscard]] auto supplied(const supplier& from, const ca::sv::str name, const ca::u32 ordinal, const ca::u32 depth) noexcept -> void* {

		if (from._module != nullptr)
			return name.empty() ? ca::pe::impl::module_symbol(from._module, ordinal) : ca::pe::impl::module_symbol(from._module, name.data());
		const auto exported = name.empty() ? from._object->_image.find(ordinal) : from._object->_image.find(name);
		return exported ? address_in(*from._object, *exported, depth) : nullptr;
	}

	/* Where exported, of o, is; through as many libraries as a sane chain of forwarders has. */
	[[nodiscard]] auto address_in(const object& o, const ca::pe::exported& exported, const ca::u32 depth) noexcept -> void* {

		constexpr ca::u32 MAX_DEPTH = 16U;

		if (exported._forwarder.empty())
			return reinterpret_cast<void*>(exported._address);
		if (depth == MAX_DEPTH)
			return nullptr;
		auto library = library_file(exported._forwarder);
		if (!library)
			return nullptr;
		const supplier* const from = supplier_named(o, library->view());
		static_cast<void>(library->cleanup());
		const ca::usz at = forwarded_library(exported._forwarder) + 1U;
		if (from == nullptr || at >= exported._forwarder.size())
			return nullptr;
		const ca::sv::str name{exported._forwarder.data() + at, exported._forwarder.size() - at};
		if (name.data()[0] != '#')
			return supplied(*from, name, 0U, depth + 1U);
		ca::u32 ordinal = 0U;
		for (ca::usz i = 1U; i < name.size() && name.data()[i] >= '0' && name.data()[i] <= '9'; ++i)
			ordinal = ordinal * 10U + static_cast<ca::u32>(name.data()[i] - '0');
		return supplied(*from, ca::sv::str{}, ordinal, depth + 1U);
	}

	/* The address of an import of o from library: the host's, then the library's, then, when there
	   is no such library, the program's. */
	[[nodiscard]] auto resolve(const object& o, const ca::sv::str library, const ca::u64 import, const session& s) noexcept -> ca::result<void*, ca::report<>> {

		const ca::sv::str name = wanted_name(o, import);
		const ca::u32 ordinal = static_cast<ca::u32>(import & 0xFFFFU);
		if (name.empty() && (import & ca::pe::import_table::BY_ORDINAL) == 0U)
			return ca::context(ca::errc::invalid_argument, "{}: malformed import from {}", o._path.view(), library);
		if (const ca::dl::host_symbol* const symbol = name.empty() ? nullptr : offered(name, s))
			return symbol->_address;
		const supplier* const from = supplier_named(o, library);
		if (from != nullptr) {
			void* const address = supplied(*from, name, ordinal, 0U);
			if (address != nullptr)
				return address;
			if (name.empty())
				return ca::context(ca::errc::no_entry, "undefined symbol #{} of {}, needed by {}", ordinal, library, o._path.view());
			return ca::context(ca::errc::no_entry, "undefined symbol {} of {}, needed by {}", name, library, o._path.view());
		}
		if (!name.empty()) {
			const auto exported = s._program.find(name);
			if (exported && exported->_forwarder.empty())
				return reinterpret_cast<void*>(exported->_address);
		}
		auto missing = ca::report<>::of(ca::errc::no_entry);
		missing.context("{}: not found", library);
		if (name.empty())
			return ca::context(ca::move(missing), "undefined symbol #{}, needed by {}", ordinal, o._path.view());
		return ca::context(ca::move(missing), "undefined symbol {}, needed by {}", name, o._path.view());
	}


	// -- RELOCATION ---------------------------------------------------------

	auto protection_of(const ca::u32 flags) noexcept -> int {

		int protection = ca::sys::protection::none;
		if ((flags & ca::pe::section_flags::read) != 0U)
			protection |= ca::sys::protection::read;
		if ((flags & ca::pe::section_flags::write) != 0U)
			protection |= ca::sys::protection::write;
		if ((flags & ca::pe::section_flags::execute) != 0U)
			protection |= ca::sys::protection::execute;
		return protection;
	}

	/* Gives every section of o the protection it asks for, or makes the ones it may not write
	   writable. */
	[[nodiscard]] auto protect_sections(object& o, const bool writable) noexcept -> ca::result<void, ca::report<>> {

		const ca::usz page = ca::sys::page_size();
		for (const ca::pe::section_header& section : o._image.sections()) {
			const ca::usz size = section._memory_size != 0U ? section._memory_size : section._file_size;
			if ((section._flags & ca::pe::section_flags::write) != 0U || size == 0U)
				continue;
			if (section._offset % page != 0U || section._offset > o._mapping.size() || size > o._mapping.size() - section._offset)
				return ca::context(ca::errc::invalid_argument, "{}: malformed section", o._path.view());
			const int protection = writable ? ca::sys::protection::read | ca::sys::protection::write : protection_of(section._flags);
			auto changed = ca::sys::mprotect(ca::span<ca::byte>{o._mapping.data() + section._offset, size}, protection);
			if (!changed)
				return ca::context(changed.error(), "{}: protecting a section", o._path.view());
		}
		return {};
	}

	/* The base relocations of o: the difference between where it is and where it was linked for
	   added to every address in it. */
	[[nodiscard]] auto relocate(object& o) noexcept -> ca::result<void, ca::report<>> {

		const ca::pe::headers& headers = o._image.headers();
		const ca::u64 difference = reinterpret_cast<ca::u64>(o._mapping.data()) - headers._base;
		if (difference == 0U)
			return {};
		if ((headers._flags & ca::pe::image_flags::relocations_stripped) != 0U)
			return ca::context(ca::errc::not_supported, "{}: linked for one address, without relocations", o._path.view());
		const auto table = o._image.directory(ca::pe::directories::relocations);
		ca::usz at = 0U;
		while (at + sizeof(ca::pe::relocation_block) <= table.size()) {
			const auto& block = *reinterpret_cast<const ca::pe::relocation_block*>(table.data() + at);
			if (block._size == 0U)
				break;
			if (block._size < sizeof(block) || block._size % sizeof(ca::u32) != 0U || block._size > table.size() - at)
				return ca::context(ca::errc::invalid_argument, "{}: malformed relocations", o._path.view());
			const auto* const entries = reinterpret_cast<const ca::u16*>(&block + 1);
			const ca::usz count = (block._size - sizeof(block)) / sizeof(ca::u16);
			for (ca::usz i = 0U; i < count; ++i) {
				const ca::u32 type = entries[i] >> 12U;
				if (type == ca::pe::relocation_block::PADDING)
					continue;
				if (type != ca::pe::relocation_block::ADDRESS)
					return ca::context(ca::errc::not_supported, "{}: relocation type {} is not supported", o._path.view(), type);
				const ca::u64 where = ca::u64{block._offset} + (entries[i] & 0xFFFU);
				if (o._image.at_offset(where, sizeof(ca::u64)) == nullptr)
					return ca::context(ca::errc::invalid_argument, "{}: relocation outside the library", o._path.view());
				ca::u64 value = 0U;
				ca::copy_bytes(&value, o._mapping.data() + where, sizeof(value));
				value += difference;
				ca::copy_bytes(o._mapping.data() + where, &value, sizeof(value));
			}
			at += block._size;
		}
		return {};
	}

	[[nodiscard]] auto bind_imports(object& o, const session& s) noexcept -> ca::result<void, ca::report<>> {

		for (const ca::pe::import_table& table : o._image.imports()) {
			const auto imports = wanted(o, table);
			if (o._image.at_offset(table._slots, imports.size() * sizeof(ca::u64), alignof(ca::u64)) == nullptr)
				return ca::context(ca::errc::invalid_argument, "{}: malformed import table", o._path.view());
			auto* const slots = reinterpret_cast<ca::u64*>(o._mapping.data() + table._slots);
			for (ca::usz i = 0U; i < imports.size(); ++i) {
				auto address = resolve(o, o._image.string(table._name), imports.data()[i], s);
				if (!address)
					return ca::failure{ca::move(address).error()};
				slots[i] = reinterpret_cast<ca::u64>(*address);
			}
		}
		return {};
	}


	// -- THREADS ------------------------------------------------------------

	/* Where address, in o, is from its base; past the end for one outside. */
	auto offset_in(const object& o, const ca::u64 address) noexcept -> ca::u64 {

		const ca::u64 base = reinterpret_cast<ca::u64>(o._mapping.data());
		return address >= base ? address - base : ~ca::u64{0U};
	}

	/* Has the system give every thread a block of o's thread-local storage, once relocated, and
	   tells o its index. */
	[[nodiscard]] auto give_thread_blocks(object& o) noexcept -> ca::result<void, ca::report<>> {

		const auto table = o._image.thread_locals();
		if (!table)
			return {};
		const ca::byte* const start = table->_end >= table->_begin ? o._image.at_offset(offset_in(o, table->_begin), table->_end - table->_begin) : nullptr;
		const ca::u64 index_at = offset_in(o, table->_index);
		if (start == nullptr || o._image.at_offset(index_at, sizeof(ca::u32), alignof(ca::u32)) == nullptr)
			return ca::context(ca::errc::invalid_argument, "{}: malformed thread-local storage", o._path.view());
		if (table->_begin == table->_end && table->_zeros_size == 0U)
			return {};
		auto file = ca::dl::impl::make_thread_image(ca::span<const ca::byte>{start, static_cast<ca::usz>(table->_end - table->_begin)}, table->_zeros_size, table->_flags);
		if (!file)
			return ca::context(file.error(), "{}: thread-local storage", o._path.view());
		auto module = ca::pe::impl::load_bytes(ca::span<const ca::byte>{file->data(), file->size()});
		static_cast<void>(file->cleanup());
		if (!module)
			return ca::context(module.error(), "{}: thread-local storage, through a library in the temporary directory", o._path.view());
		o._thread_blocks = module->data();
		const auto image = ca::pe::image::at(*module);
		const auto given = image ? image->thread_locals() : ca::optional<const ca::pe::thread_table&>{};
		if (!given)
			return ca::context(ca::errc::io_error, "{}: thread-local storage", o._path.view());
		*reinterpret_cast<ca::u32*>(o._mapping.data() + index_at) = *reinterpret_cast<const ca::u32*>(given->_index);
		return {};
	}

	/* The functions o wants called when a thread starts and ends, then its DllMain. */
	auto notify(object& o, const ca::u32 reason) noexcept -> bool {

		void* const base = o._mapping.data();
		const auto table = o._image.thread_locals();
		if (table && table->_callbacks != 0U) {
			for (const ca::u64 callback : o._image.words(offset_in(o, table->_callbacks)))
				reinterpret_cast<notice_function>(callback)(base, reason, nullptr);
		}
		const ca::u32 entry = o._image.headers()._entry;
		return entry == 0U || o._image.at_offset(entry, 1U) == nullptr || reinterpret_cast<entry_function>(o._mapping.data() + entry)(base, reason, nullptr) != 0;
	}

	/* Called by the system as each thread of the process starts and ends. */
	auto pass_on(void*, const ca::u32 reason, void*) noexcept -> void {

		if (reason == ATTACH_PROCESS || reason == DETACH_PROCESS)
			return;
		told_lock.lock();
		for (object* o = told; o != nullptr; o = o->_next)
			static_cast<void>(notify(*o, reason));
		told_lock.unlock();
	}

	/* One of the program's own thread callbacks: the linker gathers these sections, sorted, into
	   the list its thread-local storage names. */
	[[gnu::section(".CRT$XLD"), gnu::used]] const notice_function thread_notice = &pass_on;

	auto start_telling(object& o) noexcept -> void {

		told_lock.lock();
		o._next = told;
		   told = &o;
		told_lock.unlock();
	}

	auto stop_telling(object& o) noexcept -> void {

		told_lock.lock();
		for (object** link = &told; *link != nullptr; link = &(*link)->_next) {
			if (*link != &o)
				continue;
			*link = o._next;
			break;
		}
		told_lock.unlock();
	}


	// -- LIFECYCLE ----------------------------------------------------------

	[[nodiscard]] auto release_locked(object* o) noexcept -> ca::result<void>;

	auto drop_supplier(supplier& unused) noexcept -> void {

		if (unused._object != nullptr)
			static_cast<void>(release_locked(unused._object));
		if (unused._module != nullptr)
			static_cast<void>(ca::pe::impl::free_module(unused._module));
		static_cast<void>(unused.cleanup());
	}

	[[nodiscard]] auto build_scope(object& o) noexcept -> ca::result<void> {

		auto first = o._scope.append(&o);
		if (!first)
			return first;
		for (ca::usz i = 0U; i < o._scope.size(); ++i) {
			for (const supplier& needed : o._scope.data()[i]->_suppliers) {
				if (needed._object == nullptr || o._scope.view().contains(needed._object))
					continue;
				auto added = o._scope.append(needed._object);
				if (!added)
					return added;
			}
		}
		return {};
	}

	/* Initializes what o needs, then o, once; false when a DllMain refuses, which the ones that
	   ran before learn of when they are released. */
	[[nodiscard]] auto initialize(object& o, const object*& refused) noexcept -> bool {

		if (o._initialized)
			return true;
		o._initialized = true;
		for (const supplier& needed : o._suppliers) {
			if (needed._object == nullptr || initialize(*needed._object, refused))
				continue;
			o._initialized = false;
			return false;
		}
		if (!notify(o, ATTACH_PROCESS)) {
			refused = &o;
			return false;
		}
		start_telling(o);
		return true;
	}

	/* What is left of o once nothing uses it, its registry entry included. */
	[[nodiscard]] auto release_locked(object* const o) noexcept -> ca::result<void> {

		if (--o->_references != 0U)
			return {};
		if (o->_initialized) {
			stop_telling(*o);
			static_cast<void>(notify(*o, DETACH_PROCESS));
		}
		ca::result<void> outcome{};
		const auto keep = [&](const ca::result<void>& done) noexcept -> void {
			if (outcome && !done)
				outcome = done;
		};
		for (supplier& needed : o->_suppliers) {
			if (needed._object != nullptr)
				keep(release_locked(needed._object));
			if (needed._module != nullptr)
				keep(ca::pe::impl::free_module(needed._module));
			keep(needed.cleanup());
		}
		if (o->_unwinds)
			ca::pe::impl::remove_functions(o->_image.directory(ca::pe::directories::exceptions).data());
		if (o->_thread_blocks != nullptr)
			keep(ca::pe::impl::free_bytes(o->_thread_blocks));
		keep(ca::pe::impl::unmap_file(o->_mapping));
		for (ca::usz i = 0U; i < registry.size(); ++i) {
			if (registry.data()[i].get() != o)
				continue;
			auto removed = registry.pop(i);
			if (removed)
				keep(removed->cleanup());
			break;
		}
		return outcome;
	}

	/* Everything between the mapping of o and its first instruction. */
	[[nodiscard]] auto prepare(object& o, const session& s) noexcept -> ca::result<void, ca::report<>> {

		if (!o._image.directory(ca::pe::directories::managed_code).empty())
			return ca::context(ca::errc::not_supported, "{}: managed code", o._path.view());
		auto done = protect_sections(o, true);
		if (done)
			done = relocate(o);
		if (done)
			done = bind_imports(o, s);
		if (done)
			done = give_thread_blocks(o);
		if (done)
			done = protect_sections(o, false);
		if (!done)
			return done;
		ca::pe::impl::flush_code(o._mapping);
		const auto functions = o._image.directory(ca::pe::directories::exceptions);
		if (!functions.empty())
			o._unwinds = ca::pe::impl::add_functions(functions.data(), functions.size(), o._mapping.data());
		o._relocated = true;
		return {};
	}

	[[nodiscard]] auto load_locked(const ca::sv::str name, session& s) noexcept -> ca::result<object*, ca::report<>> {

		auto root = acquire_root(name, s);
		if (!root)
			return root;
		const auto abort_load = [&](ca::failure<ca::report<>>&& failed) noexcept -> ca::result<object*, ca::report<>> {
			static_cast<void>(release_locked(*root));
			return ca::move(failed);
		};
		for (ca::usz i = 0U; i < s._fresh.size(); ++i) {
			auto added = add_suppliers(*s._fresh.data()[i], s);
			if (!added)
				return abort_load(ca::failure{ca::move(added).error()});
		}
		for (object* const o : s._fresh) {
			auto scoped = build_scope(*o);
			if (!scoped)
				return abort_load(ca::context(scoped.error(), "loading {}", name));
		}
		for (ca::usz i = s._fresh.size(); i > 0U; --i) {
			auto prepared = prepare(*s._fresh.data()[i - 1U], s);
			if (!prepared)
				return abort_load(ca::failure{ca::move(prepared).error()});
		}
		const object* refused = nullptr;
		if (!initialize(**root, refused))
			return abort_load(ca::context(ca::errc::canceled, "{}: its DllMain failed", refused->_path.view()));
		return root;
	}

} // namespace


[[nodiscard]] auto ca::dl::impl::load(const ca::sv::str name, const ca::borrowed_slice<const ca::dl::host_symbol> host) noexcept -> ca::result<ca::dl::impl::object*, ca::report<>> {

	const auto program = ca::pe::image::at(ca::pe::impl::program());
	session s{host, program ? *program : ca::pe::image{}, {}};
	registry_lock.lock();
	auto loaded = load_locked(name, s);
	registry_lock.unlock();
	static_cast<void>(s._fresh.cleanup());
	return loaded;
}

[[nodiscard]] auto ca::dl::impl::release(ca::dl::impl::object* const object) noexcept -> ca::result<void> {

	registry_lock.lock();
	auto released = release_locked(object);
	registry_lock.unlock();
	return released;
}

[[nodiscard]] auto ca::dl::impl::lookup(const ca::dl::impl::object& object, const ca::sv::str name) noexcept -> ca::optional<void*> {

	for (const ca::dl::impl::object* const o : object._scope) {
		const auto exported = o->_image.find(name);
		void* const address = exported ? address_in(*o, *exported, 0U) : nullptr;
		if (address != nullptr)
			return ca::optional<void*>{address};
	}
	return ca::optional<void*>{};
}

#endif
