#ifndef ca_primitives_utility_offset_of_hpp
#define ca_primitives_utility_offset_of_hpp


// -- OFFSET OF --------------------------------------------------------------

/* @DOC offsetof: the byte offset of member in the standard-layout type, a constant expression
   of type ca::usz. A macro, as member is a name, not a value. */
#define ca_offset_of(type, member) __builtin_offsetof(type, member)

#endif // ca_primitives_utility_offset_of_hpp
