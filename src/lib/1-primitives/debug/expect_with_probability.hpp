#ifndef ca_primitives_debug_expect_with_probability_hpp
#define ca_primitives_debug_expect_with_probability_hpp


// -- EXPECT WITH PROBABILITY ------------------------------------------------

/* @DOC `ca_expect_with_probability(value, expected, p)`: as ca_expect, value equal to expected
   with probability p, a constant from 0 to 1. Branch weights a fixed [[likely]] cannot give:
   0.5 says the branch is unpredictable. */
#define ca_expect_with_probability(value, expected, p) __builtin_expect_with_probability((value), (expected), (p))

#endif // ca_primitives_debug_expect_with_probability_hpp
