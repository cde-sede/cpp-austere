#ifndef ca_primitives_math_fp_category_hpp
#define ca_primitives_math_fp_category_hpp


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- FP CATEGORY --------------------------------------------------------

	namespace math {

		/* @DOC What ca::math::fpclassify answers, in the order and values of glibc's FP_*. */
		enum class fp_category : int {
			nan       = 0,
			infinite  = 1,
			zero      = 2,
			subnormal = 3,
			normal    = 4,
		};

	} // namespace math

} // namespace ca

#endif // ca_primitives_math_fp_category_hpp
