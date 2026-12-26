#include "1-primitives/config/platform.hpp"
#include "1-primitives/utility/move.hpp"
#include "2-vocabulary/failure.hpp"
#include "3-system/file/close.hpp"
#include "3-system/file/dup_from.hpp"
#include "3-system/file/open.hpp"
#include "3-system/fs/options.hpp"
#include "3-system/process/impl/child_pipe.hpp"
#include "3-system/process/pidfd_open.hpp"
#include "3-system/process/posix_spawnp.hpp"
#include "3-system/process/spawn_actions.hpp"
#include "3-system/trace/context.hpp"
#include "6-resources/process/impl/launch.hpp"


namespace ca {


	namespace process {


		namespace impl {

			class child_access final {


				private:

					using self = ca::process::impl::child_access;


				public:

					[[nodiscard]] static auto make(const ca::i32 id, ca::fs::descriptor (&ours)[3], ca::fs::descriptor&& exit) noexcept -> ca::process::child {
						return ca::process::child{id, ca::move(ours[0]), ca::move(ours[1]), ca::move(ours[2]), ca::move(exit)};
					}

			}; // class child_access

		} // namespace impl

	} // namespace process

} // namespace ca

static constexpr int FIRST_FREE = 3;
static constexpr int CLOEXEC = ca::fs::cloexec_t::OPEN_VALUE;
static constexpr const char* NULL_DEVICE = ca_platform(windows) ? "NUL" : "/dev/null";

/* Owns fd, or a duplicate above the standard streams when it is one of them. */
[[nodiscard]] static auto raised(const int fd) noexcept -> ca::result<ca::fs::descriptor> {

	if (fd >= FIRST_FREE)
		return ca::fs::descriptor::adopt(fd);
	const auto copy = ca::sys::dup_from(fd, FIRST_FREE, true);
	const auto closed = ca::sys::close(fd);
	if (!copy) [[unlikely]]
		return copy.propagate();
	auto owned = ca::fs::descriptor::adopt(*copy);
	if (!closed) [[unlikely]] {
		static_cast<void>(owned.cleanup());
		return closed.propagate();
	}
	return owned;
}

[[nodiscard]] static auto open_pipe(const bool is_input, ca::fs::descriptor& ours, ca::fs::descriptor& theirs) noexcept -> ca::result<void> {

	const auto ends = ca::sys::impl::child_pipe(is_input);
	if (!ends) [[unlikely]]
		return ends.propagate();
	auto read = raised(ends->read_end());
	auto write = raised(ends->write_end());
	if (read)
		(is_input ? theirs : ours) = ca::move(*read);
	if (write)
		(is_input ? ours : theirs) = ca::move(*write);
	if (!read) [[unlikely]]
		return read.propagate();
	if (!write) [[unlikely]]
		return write.propagate();
	return ca::result<void>{};
}

/* Opens what stream takes; source is the descriptor the child duplicates, -1 to inherit. */
[[nodiscard]] static auto prepare(const ca::process::stdio stream, const bool is_input, ca::fs::descriptor& ours, ca::fs::descriptor& theirs, int& source) noexcept -> ca::result<void> {

	using kind = ca::process::impl::stdio_kind;
	switch (stream.kind()) {
		case kind::unset:
		case kind::inherit:
			return ca::result<void>{};
		case kind::given: {
			source = stream.fd();
			if (source >= FIRST_FREE)
				return ca::result<void>{};
			const auto copy = ca::sys::dup_from(source, FIRST_FREE, true);
			if (!copy) [[unlikely]]
				return copy.propagate();
			theirs = ca::fs::descriptor::adopt(*copy);
			break;
		}
		case kind::null: {
			const auto opened = ca::sys::open(NULL_DEVICE, (is_input ? ca::fs::access::READ_ONLY : ca::fs::access::WRITE_ONLY) | CLOEXEC, 0U);
			if (!opened) [[unlikely]]
				return opened.propagate();
			auto null = raised(*opened);
			if (!null) [[unlikely]]
				return null.propagate();
			theirs = ca::move(*null);
			break;
		}
		case kind::piped: {
			auto opened = open_pipe(is_input, ours, theirs);
			if (!opened) [[unlikely]]
				return opened;
			break;
		}
	}
	source = theirs.native();
	return ca::result<void>{};
}

[[nodiscard]] static auto add_actions(ca::sys::spawn_actions& actions, const char* const directory, const int (&sources)[3]) noexcept -> ca::result<void> {

	if (directory != nullptr) {
		auto added = actions.add_chdir(directory);
		if (!added) [[unlikely]]
			return added;
	}
	for (int stream = 0; stream < 3; ++stream) {
		if (sources[stream] == -1)
			continue;
		auto added = actions.add_dup2(sources[stream], stream);
		if (!added) [[unlikely]]
			return added;
	}
	return ca::result<void>{};
}

[[nodiscard]] static auto spawn(const ca::process::impl::launch& launch, const int (&sources)[3]) noexcept -> ca::result<ca::i32> {

	auto actions = ca::sys::spawn_actions::make();
	if (!actions) [[unlikely]]
		return actions.propagate();
	const auto added = add_actions(*actions, launch._directory, sources);
	auto id = added ? ca::sys::posix_spawnp(launch._program, launch._arguments, launch._environment, &*actions, launch._options) : ca::result<ca::i32>{ca::failure{added.error()}};
	static_cast<void>(actions->cleanup());
	return id;
}

[[nodiscard]] static auto prepare_and_spawn(const ca::process::impl::launch& launch, ca::fs::descriptor (&ours)[3], ca::fs::descriptor (&theirs)[3]) noexcept -> ca::result<ca::i32> {

	int sources[3]{-1, -1, -1};
	for (int stream = 0; stream < 3; ++stream) {
		const auto prepared = prepare(launch._streams[stream], stream == 0, ours[stream], theirs[stream], sources[stream]);
		if (!prepared) [[unlikely]]
			return ca::trace::context(prepared.error(), "opening the streams of a child process");
	}
	auto id = spawn(launch, sources);
	if (!id) [[unlikely]]
		return ca::trace::context(id.error(), "starting a child process");
	return id;
}

[[nodiscard]] auto ca::process::impl::start(const ca::process::impl::launch& launch) noexcept -> ca::result<ca::process::child> {

	const auto closed = [](void) noexcept -> ca::fs::descriptor {
		return ca::fs::descriptor::adopt(-1);
	};
	ca::fs::descriptor ours[3]{closed(), closed(), closed()};
	ca::fs::descriptor theirs[3]{closed(), closed(), closed()};
	const auto id = prepare_and_spawn(launch, ours, theirs);
	for (ca::fs::descriptor& descriptor : theirs)
		static_cast<void>(descriptor.cleanup());
	if (!id) [[unlikely]] {
		for (ca::fs::descriptor& descriptor : ours)
			static_cast<void>(descriptor.cleanup());
		return id.propagate();
	}
	auto exit = closed();
	const auto opened = ca::sys::pidfd_open(*id);
	if (opened) {
		auto high = raised(*opened);
		if (high)
			exit = ca::move(*high);
	}
	return ca::process::impl::child_access::make(*id, ours, ca::move(exit));
}
