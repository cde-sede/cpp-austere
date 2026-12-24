#ifndef ca_system_file_file_events_hpp
#define ca_system_file_file_events_hpp

#include "1-primitives/integers/u32.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SYS ----------------------------------------------------------------

	namespace sys {


		// -- FILE EVENTS ----------------------------------------------------

		/* @DOC What inotify_add watches a file or a directory's entries for, and what an
		   inotify_event reports, combined with |. Values are checked against <sys/inotify.h> when
		   the library builds.
		   - Watched and reported: accessed to moved_self; closed_written is the end of a writer,
		     the usual sign that a file is complete. moved_from and moved_to of one rename share a
		     cookie.
		   - Reported only: unmounted, overflowed (events were lost), ignored (the watch is gone),
		     directory (the subject is one).
		   - Watch only: only_directory (fail with not_a_directory on anything else), no_follow (a
		     symlink itself), skip_unlinked (no events for entries unlinked but open), add (to the
		     events already watched, which are replaced otherwise), once (one event, then
		     ignored). */
		namespace file_events {

			inline constexpr ca::u32 accessed             = 0x001U;
			inline constexpr ca::u32 modified             = 0x002U;
			inline constexpr ca::u32 attributes           = 0x004U;
			inline constexpr ca::u32 closed_written       = 0x008U;
			inline constexpr ca::u32 closed_unwritten     = 0x010U;
			inline constexpr ca::u32 opened               = 0x020U;
			inline constexpr ca::u32 moved_from           = 0x040U;
			inline constexpr ca::u32 moved_to             = 0x080U;
			inline constexpr ca::u32 created              = 0x100U;
			inline constexpr ca::u32 deleted              = 0x200U;
			inline constexpr ca::u32 deleted_self         = 0x400U;
			inline constexpr ca::u32 moved_self           = 0x800U;

			inline constexpr ca::u32 unmounted            = 0x2000U;
			inline constexpr ca::u32 overflowed           = 0x4000U;
			inline constexpr ca::u32 ignored              = 0x8000U;
			inline constexpr ca::u32 directory            = 0x4000'0000U;

			inline constexpr ca::u32 only_directory       = 0x0100'0000U;
			inline constexpr ca::u32 no_follow            = 0x0200'0000U;
			inline constexpr ca::u32 skip_unlinked        = 0x0400'0000U;
			inline constexpr ca::u32 add                  = 0x2000'0000U;
			inline constexpr ca::u32 once                 = 0x8000'0000U;

		} // namespace file_events

	} // namespace sys

} // namespace ca

#endif // ca_system_file_file_events_hpp
