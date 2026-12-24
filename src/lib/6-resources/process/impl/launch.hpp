#ifndef ca_resources_process_impl_launch_hpp
#define ca_resources_process_impl_launch_hpp

#include "2-vocabulary/result.hpp"
#include "3-system/process/spawn_options.hpp"
#include "6-resources/process/child.hpp"
#include "6-resources/process/stdio.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- PROCESS ------------------------------------------------------------

	namespace process {


		// -- LAUNCH ---------------------------------------------------------

		namespace impl {

			/* @DOC A command as the system takes it, borrowed from the command for the call: the
			   program, its null-terminated arguments and environment (null: ours), its directory
			   (null: ours), and streams 0, 1 and 2. */
			struct launch final {
					using self = ca::process::impl::launch;
					const char* _program;
					char* const* _arguments;
					char* const* _environment;
					const char* _directory;
					ca::sys::spawn_options _options;
					ca::process::stdio _streams[3];
			}; // struct launch

			/* @DOC Starts it. Every descriptor opened on the way is close-on-exec and above 2, so
			   placing one stream never overwrites the source of another, nor does a pipe end of
			   ours become a standard stream of a process that closed its own. On failure nothing
			   stays open and no child is left. */
			[[nodiscard]] auto start(const ca::process::impl::launch& launch) noexcept -> ca::result<ca::process::child>;

		} // namespace impl

	} // namespace process

} // namespace ca

#endif // ca_resources_process_impl_launch_hpp
