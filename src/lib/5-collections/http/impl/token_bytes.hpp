#ifndef ca_collections_http_impl_token_bytes_hpp
#define ca_collections_http_impl_token_bytes_hpp

#include "1-primitives/utility/initializer_list.hpp"
#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/usz.hpp"


// -- CA HTTP IMPL NAMESPACE -------------------------------------------------

namespace ca::http::impl {


	// -- TOKEN BYTES --------------------------------------------------------

	/* @DOC The bytes a token (a method, a field name) is made of, RFC 9110 5.6.2: each mapped to
	   its lowercase, every other byte to 0. */
	struct token_bytes final {

			using self = ca::http::impl::token_bytes;

			char _lower[256];

			consteval token_bytes(void) noexcept
			: _lower{} {

				for (ca::usz c = '0'; c <= '9'; ++c)
					_lower[c] = static_cast<char>(c);
				for (ca::usz c = 'a'; c <= 'z'; ++c)
					_lower[c] = static_cast<char>(c);
				for (ca::usz c = 'A'; c <= 'Z'; ++c)
					_lower[c] = static_cast<char>(c + 32U);
				for (const char c : {'!', '#', '$', '%', '&', '\'', '*', '+', '-', '.', '^', '_', '`', '|', '~'})
					_lower[static_cast<ca::u8>(c)] = c;
			}

			/* @DOC c in lowercase, 0 when no token holds it. */
			[[nodiscard]] constexpr auto operator[](const char c) const noexcept -> char {
				return _lower[static_cast<ca::u8>(c)];
			}

	}; // struct token_bytes

	/* @DOC The one table. */
	inline constexpr ca::http::impl::token_bytes TOKEN_BYTES{};

} // namespace ca::http::impl

#endif // ca_collections_http_impl_token_bytes_hpp
