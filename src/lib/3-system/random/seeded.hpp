#ifndef ca_system_random_seeded_hpp
#define ca_system_random_seeded_hpp

#include "2-vocabulary/random/generator.hpp"
#include "2-vocabulary/result.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- RANDOM -------------------------------------------------------------

	namespace random {


		// -- SEEDED ---------------------------------------------------------

		/* @DOC A generator in a state the system drew: 256 bits from ca::sys::getentropy, another
		   sequence at every call. Fails as getentropy does. */
		[[nodiscard]] auto seeded(void) noexcept -> ca::result<ca::random::generator>;

	} // namespace random

} // namespace ca

#endif // ca_system_random_seeded_hpp
