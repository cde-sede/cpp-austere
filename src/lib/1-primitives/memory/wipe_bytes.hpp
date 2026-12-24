#ifndef ca_primitives_memory_wipe_bytes_hpp
#define ca_primitives_memory_wipe_bytes_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/fill_bytes.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- WIPE BYTES ---------------------------------------------------------

	/* @DOC Zeroes count bytes at data for good: unlike fill_bytes, never dropped as a store nothing
	   reads. For keys and other secrets, before their memory is given back. */
	inline auto wipe_bytes(void* const data, const ca::usz count) noexcept -> void {

		ca::fill_bytes(data, 0U, count);
		__asm__ volatile("" : : "r"(data) : "memory");
	}

} // namespace ca

#endif // ca_primitives_memory_wipe_bytes_hpp
