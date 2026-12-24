#ifndef ca_resources_io_impl_async_frame_hpp
#define ca_resources_io_impl_async_frame_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/construct_at.hpp"
#include "1-primitives/memory/max_alignment.hpp"
#include "4-lifecycle/memory/allocation.hpp"
#include "4-lifecycle/memory/as_allocator.hpp"
#include "4-lifecycle/memory/heap.hpp"
#include "4-lifecycle/memory/is_allocator.hpp"
#include "4-lifecycle/memory/is_allocator_source.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- IO -----------------------------------------------------------------

	namespace io {


		// -- ASYNC FRAME ----------------------------------------------------

		namespace impl {

			/* @DOC What follows a frame in its block: how to give the block back, and a copy of the
			   allocator it came from. */
			struct async_tail { // final: ignore
					using self = ca::io::impl::async_tail;
					void (*_release)(self& tail, void* frame, ca::usz size) noexcept;
			}; // struct async_tail

			template <ca::is_allocator A>
			struct alignas(ca::max_alignment) async_tail_of final : ca::io::impl::async_tail {
					using self = ca::io::impl::async_tail_of<A>;
					[[no_unique_address]] A _allocator;

					explicit async_tail_of(const A& allocator) noexcept
					: ca::io::impl::async_tail{&self::_give_back}, _allocator{allocator} {
					}

					static auto _give_back(ca::io::impl::async_tail& tail, void* const frame, const ca::usz size) noexcept -> void {

						const A allocator = static_cast<self&>(tail)._allocator;
						allocator.deallocate(ca::allocation{frame, size + sizeof(self)}, ca::max_alignment);
					}

			}; // struct async_tail_of


			/* @DOC An allocator or a resource as a coroutine's first parameter. In a lambda that is
			   the closure, incomplete when gcc asks: no type to ask is_allocator_source about. */
			template <typename R>
			concept is_frame_source = requires { sizeof(R); } && ca::is_allocator_source<R>;


			/* @DOC Where the frames of ca::io::async come from: the allocator or allocator resource
			   the coroutine takes as its first parameter, else ca::heap. A failed allocation is a
			   null frame, which the compiler turns into
			   get_return_object_on_allocation_failure(). */
			class async_frame { // final: ignore


				private:

					// -- private types --------------------------------------

					using self = ca::io::impl::async_frame;


				public:

					// -- operators ------------------------------------------

					[[nodiscard]] static auto operator new(const ca::usz size) noexcept -> void* {
						return self::_allocate(size, ca::heap{});
					}

					template <ca::io::impl::is_frame_source R, typename... Args>
					[[nodiscard]] static auto operator new(const ca::usz size, R& source, Args&...) noexcept -> void* {
						return self::_allocate(size, ca::as_allocator(source));
					}

					static auto operator delete(void* const frame, const ca::usz size) noexcept -> void {

						const ca::usz rounded = self::_rounded(size);
						ca::io::impl::async_tail& tail = *reinterpret_cast<ca::io::impl::async_tail*>(static_cast<ca::byte*>(frame) + rounded);
						tail._release(tail, frame, rounded);
					}


				private:

					// -- private methods ------------------------------------

					[[nodiscard]] static constexpr auto _rounded(const ca::usz size) noexcept -> ca::usz {
						return (size + ca::max_alignment - 1U) & ~(ca::max_alignment - 1U);
					}

					template <ca::is_allocator A>
					[[nodiscard]] static auto _allocate(const ca::usz size, const A& allocator) noexcept -> void* {

						using tail = ca::io::impl::async_tail_of<A>;
						const ca::usz rounded = self::_rounded(size);
						const auto block = allocator.allocate(rounded + sizeof(tail), ca::max_alignment);
						if (!block) [[unlikely]]
							return nullptr;
						ca::construct_at(reinterpret_cast<tail*>(static_cast<ca::byte*>(block->data()) + rounded), allocator);
						return block->data();
					}

			}; // class async_frame

		} // namespace impl

	} // namespace io

} // namespace ca

#endif // ca_resources_io_impl_async_frame_hpp
