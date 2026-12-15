/* @DOC The two std names coroutines need. The compiler finds a coroutine's promise through
   std::coroutine_traits<R, Args...> and hands awaiters a std::coroutine_handle<P>, made by its
   from_address, so both must be called that, in std. One frame pointer, as libstdc++'s and
   libc++'s. When a standard library's <coroutine> came first, its definitions are used; after
   these, the libstdc++ and libc++ guards are set so theirs adds nothing. ca code spells them
   ca::coroutine_traits and ca::coroutine_handle. */

#ifndef ca_primitives_coroutine_impl_std_coroutine_hpp
#define ca_primitives_coroutine_impl_std_coroutine_hpp

#include "1-primitives/utility/addressof.hpp"

#if !defined(_GLIBCXX_COROUTINE) && !defined(_LIBCPP_COROUTINE) // norm: ignore
#define _GLIBCXX_COROUTINE // norm: ignore
#define _LIBCPP_COROUTINE // norm: ignore


// -- STD NAMESPACE ----------------------------------------------------------

namespace std { // norm: ignore


	// -- COROUTINE TRAITS ---------------------------------------------------

	/* @DOC The promise type of a coroutine returning R and taking Args: R::promise_type, when R
	   has one. Specialized to give a promise to a type that cannot have it. */
	template <typename R, typename... Args>
	struct coroutine_traits final {


		private:

			// -- private types ----------------------------------------------

			using self = std::coroutine_traits<R, Args...>; // norm: ignore

	}; // struct coroutine_traits

	template <typename R, typename... Args>
	requires requires { typename R::promise_type; }
	struct coroutine_traits<R, Args...> final {


		private:

			// -- private types ----------------------------------------------

			using self = std::coroutine_traits<R, Args...>; // norm: ignore


		public:

			// -- public types -----------------------------------------------

			using promise_type = typename R::promise_type;

	}; // struct coroutine_traits


	// -- COROUTINE HANDLE ---------------------------------------------------

	/* @DOC A suspended coroutine: its frame's address, borrowed. Resuming, testing or destroying
	   a coroutine that is not suspended is undefined; destroying ends the frame, every handle to
	   it then dangling. coroutine_handle<> holds any coroutine, coroutine_handle<P> one with
	   promise P, which it reaches. */
	template <typename P = void>
	class coroutine_handle;

	template <>
	class coroutine_handle<void> final {


		private:

			// -- private types ----------------------------------------------

			using self = std::coroutine_handle<void>; // norm: ignore


			// -- private members --------------------------------------------

			void* _frame;


		public:

			// -- public lifecycle -------------------------------------------

			constexpr coroutine_handle(void) noexcept
			: _frame{nullptr} {
			}

			constexpr coroutine_handle(decltype(nullptr)) noexcept
			: _frame{nullptr} {
			}


			// -- accessors --------------------------------------------------

			/* @DOC The handle of the frame at address, as address() gave it. */
			[[nodiscard]] static constexpr auto from_address(void* const address) noexcept -> self {

				self handle;
				handle._frame = address;
				return handle;
			}

			[[nodiscard]] constexpr auto address(void) const noexcept -> void* {
				return _frame;
			}

			constexpr explicit operator bool(void) const noexcept {
				return _frame != nullptr;
			}

			/* @DOC Whether the coroutine is suspended at its final suspend point. */
			[[nodiscard]] auto done(void) const noexcept -> bool {
				return __builtin_coro_done(_frame);
			}

			[[nodiscard]] friend constexpr auto operator==(const self a, const self b) noexcept -> bool {
				return a._frame == b._frame;
			}


			// -- methods ----------------------------------------------------

			/* @DOC Runs the coroutine until it next suspends or ends. */
			auto resume(void) const noexcept -> void {
				__builtin_coro_resume(_frame);
			}

			/* @DOC Ends the frame: its locals and promise destroyed, its memory freed. */
			auto destroy(void) const noexcept -> void {
				__builtin_coro_destroy(_frame);
			}

	}; // class coroutine_handle

	template <typename P>
	class coroutine_handle final {


		private:

			// -- private types ----------------------------------------------

			using self = std::coroutine_handle<P>; // norm: ignore


			// -- private members --------------------------------------------

			void* _frame;


		public:

			// -- public lifecycle -------------------------------------------

			constexpr coroutine_handle(void) noexcept
			: _frame{nullptr} {
			}

			constexpr coroutine_handle(decltype(nullptr)) noexcept
			: _frame{nullptr} {
			}


			// -- accessors --------------------------------------------------

			[[nodiscard]] static constexpr auto from_address(void* const address) noexcept -> self {

				self handle;
				handle._frame = address;
				return handle;
			}

			/* @DOC The handle of the coroutine whose promise is promise. */
			[[nodiscard]] static auto from_promise(P& promise) noexcept -> self {
				return self::from_address(__builtin_coro_promise(static_cast<void*>(ca::addressof(promise)), alignof(P), true));
			}

			[[nodiscard]] constexpr auto address(void) const noexcept -> void* {
				return _frame;
			}

			constexpr explicit operator bool(void) const noexcept {
				return _frame != nullptr;
			}

			constexpr operator std::coroutine_handle<void>(void) const noexcept { // norm: ignore
				return std::coroutine_handle<void>::from_address(_frame); // norm: ignore
			}

			[[nodiscard]] auto done(void) const noexcept -> bool {
				return __builtin_coro_done(_frame);
			}

			/* @DOC The promise in the frame. */
			[[nodiscard]] auto promise(void) const noexcept -> P& {
				return *static_cast<P*>(__builtin_coro_promise(_frame, alignof(P), false));
			}

			[[nodiscard]] friend constexpr auto operator==(const self a, const self b) noexcept -> bool {
				return a._frame == b._frame;
			}


			// -- methods ----------------------------------------------------

			auto resume(void) const noexcept -> void {
				__builtin_coro_resume(_frame);
			}

			auto destroy(void) const noexcept -> void {
				__builtin_coro_destroy(_frame);
			}

	}; // class coroutine_handle

} // namespace std

#endif

#endif // ca_primitives_coroutine_impl_std_coroutine_hpp
