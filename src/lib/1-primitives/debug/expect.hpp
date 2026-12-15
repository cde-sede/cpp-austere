#ifndef ca_primitives_debug_expect_hpp
#define ca_primitives_debug_expect_hpp


// -- EXPECT -----------------------------------------------------------------

/* @DOC `ca_expect(value, expected)`: value, which the optimizer then takes as usually equal to
   expected (__builtin_expect, both long). A macro: through a function, clang drops the hint
   before inlining. On a branch, prefer [[likely]] and [[unlikely]]. */
#define ca_expect(value, expected) __builtin_expect((value), (expected))

#endif // ca_primitives_debug_expect_hpp
