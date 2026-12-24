#ifndef ca_resources_io_impl_sleep_awaiter_hpp
#define ca_resources_io_impl_sleep_awaiter_hpp

#include "1-primitives/integers/i64.hpp"
#include "2-vocabulary/result.hpp"
#include "6-resources/io/impl/async_wait.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		// -- SLEEP AWAITER --------------------------------------------------

		namespace impl {

			/* @DOC What ca::io::sleep_for and sleep_until return, to await at once. */
			class sleep_awaiter final : public ca::io::impl::async_wait {


				private:

					// -- private types --------------------------------------

					using self = ca::io::impl::sleep_awaiter;


				public:

					// -- public lifecycle -----------------------------------

					sleep_awaiter(const bool absolute, const ca::i64 nanoseconds) noexcept
					: ca::io::impl::async_wait{absolute, nanoseconds} {
					}


					// -- methods --------------------------------------------

					[[nodiscard]] auto await_resume(void) const noexcept -> ca::result<void> {

						const auto outcome = this->_outcome();
						if (!outcome) [[unlikely]]
							return outcome.propagate();
						return ca::result<void>{};
					}

			}; // class sleep_awaiter

		} // namespace impl

	} // namespace io

} // namespace ca

#endif // ca_resources_io_impl_sleep_awaiter_hpp
