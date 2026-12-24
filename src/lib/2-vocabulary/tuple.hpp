#ifndef ca_vocabulary_tuple_hpp
#define ca_vocabulary_tuple_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/is_trivially_relocatable.hpp"
#include "1-primitives/traits/is_reference.hpp"
#include "1-primitives/utility/move.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- TUPLE --------------------------------------------------------------

	namespace impl {

		template <ca::usz I, typename First, typename... Rest>
		struct tuple_element_of final {
				using self = ca::impl::tuple_element_of<I, First, Rest...>;
				using type = typename ca::impl::tuple_element_of<I - 1U, Rest...>::type;
		}; // struct tuple_element_of

		template <typename First, typename... Rest>
		struct tuple_element_of<0U, First, Rest...> final {
				using self = ca::impl::tuple_element_of<0U, First, Rest...>;
				using type = First;
		}; // struct tuple_element_of

	} // namespace impl


	/* @DOC One value of each of Ts, in place, read with get<I>(): what a function returning several
	   things of different types returns when they need no names. It owns nothing itself: elements
	   that need cleanup() get it one by one. No structured bindings, which would take definitions
	   in std. */
	template <typename... Ts>
	class tuple;

	template <>
	class tuple<> final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tuple<>;


		public:

			// -- public constants -------------------------------------------

			static constexpr ca::usz SIZE = 0U;


			// -- comparisons ------------------------------------------------

			[[nodiscard]] constexpr auto operator==(const self&) const noexcept -> bool = default;

	}; // class tuple

	template <typename First, typename... Rest>
	class tuple<First, Rest...> final {


		private:

			// -- private types ----------------------------------------------

			using self = ca::tuple<First, Rest...>;

			static_assert(!ca::is_reference<First>, "ca::tuple: an element is a reference; hold a pointer");


		public:

			// -- public types -----------------------------------------------

			/* @DOC The type of element I. */
			template <ca::usz I>
			requires (I <= sizeof...(Rest))
			using element = typename ca::impl::tuple_element_of<I, First, Rest...>::type;


			// -- public constants -------------------------------------------

			static constexpr ca::usz SIZE = 1U + sizeof...(Rest);

			static constexpr bool TRIVIALLY_RELOCATABLE = (ca::is_trivially_relocatable<First> && ... && ca::is_trivially_relocatable<Rest>);


		private:

			// -- private members --------------------------------------------

			First _first;
			[[no_unique_address]] ca::tuple<Rest...> _rest;


		public:

			// -- public lifecycle -------------------------------------------

			constexpr explicit(sizeof...(Rest) == 0U) tuple(First first, Rest... rest) noexcept
			: _first{ca::move(first)}, _rest{ca::move(rest)...} {
			}


			// -- element access ---------------------------------------------

			/* @DOC Element I. */
			template <ca::usz I>
			requires (I <= sizeof...(Rest))
			[[nodiscard]] constexpr auto get(void) & noexcept -> element<I>& {

				if constexpr (I == 0U)
					return _first;
				else
					return _rest.template get<I - 1U>();
			}

			template <ca::usz I>
			requires (I <= sizeof...(Rest))
			[[nodiscard]] constexpr auto get(void) const& noexcept -> const element<I>& {

				if constexpr (I == 0U)
					return _first;
				else
					return _rest.template get<I - 1U>();
			}

			template <ca::usz I>
			requires (I <= sizeof...(Rest))
			[[nodiscard]] constexpr auto get(void) && noexcept -> element<I>&& {
				return ca::move(this->template get<I>());
			}


			// -- comparisons ------------------------------------------------

			[[nodiscard]] constexpr auto operator==(const self&) const noexcept -> bool = default;

	}; // class tuple

	template <typename... Ts>
	tuple(Ts...) -> tuple<Ts...>; // qualify: ignore

} // namespace ca

#endif // ca_vocabulary_tuple_hpp
