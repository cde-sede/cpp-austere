#include "1-primitives/config/platform.hpp"
#include "1-primitives/traits/aligned_storage.hpp"
#include "3-system/memory/malloc_alignment.hpp"

#include <stddef.h>


#if ca_platform(macos)
/* malloc aligns to 16 on both CPUs; max_align_t is 8 on arm64, whose long double is a double. */
static_assert(ca::max_alignment == 16U && ca::max_alignment >= alignof(::max_align_t));
static_assert(ca::sys::malloc_alignment == 16U);
static_assert(alignof(ca::aligned_storage<1U>) == 16U);
#else
static_assert(ca::max_alignment == alignof(::max_align_t));
static_assert(ca::sys::malloc_alignment == alignof(::max_align_t));
static_assert(alignof(ca::aligned_storage<1U>) == alignof(::max_align_t));
#endif
