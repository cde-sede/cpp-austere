#ifndef ca_primitives_numeric_clamp_hpp
#define ca_primitives_numeric_clamp_hpp


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- CLAMP --------------------------------------------------------------

	/* @DOC x brought into [low, high]: low when less, high when greater, else x (a NaN stays). A
	   reference to one of the three, as min and max; low is not above high. */
	template <typename T>
	[[nodiscard]] constexpr auto clamp(const T& x, const T& low, const T& high) noexcept -> const T& {
		return x < low ? low : high < x ? high : x;
	}

} // namespace ca

#endif // ca_primitives_numeric_clamp_hpp
