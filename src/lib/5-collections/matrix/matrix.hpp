/* @DOC Performance of ca::matrix<T, R, C, Order>.

   Layout: R * C elements in the object, nothing else, column after column (element (r, c) at
   c * R + r) or, row-major, row after row (r * C + c): sizeof(matrix<T, R, C>) is R * C * sizeof(T), alignment alignof(T). No pointer,
   no allocation.

   | Operation | Time | Notes |
   |---|---|---|
   | operator[], get, data | O(1) | bounds compared against constants; folds away for constant indices |
   | +, -, * and / by a number, hadamard, ==, transposed | O(R C) | |
   | product with a C by K matrix | O(R C K) | whole columns (rows when both are row-major) weighted and summed; element by element for a row-major by a column-major |
   | determinant, solve for K columns | O(N^3 + K N^2) | elimination, partial pivoting; solve copies a row-major matrix to column-major first |
   | inverse | O(N^3) | Gauss-Jordan on whole columns (rows when row-major), partial pivoting |

   Space: exactly the elements; solve, inverse and determinant work on one copy on the stack.
   Everything is by value, so large matrices (hundreds of rows) belong elsewhere.

   Locality and alignment: contiguous; vector loads are unaligned ones, which cost the same
   inside a cache line. A column (or row) of 2, 4 or 8 elements fills vector registers
   without a shuffle; three do not and are computed element by element.

   Copy and move: as bytes; trivially copyable, TRIVIALLY_RELOCATABLE.

   Inlining: every member is an inline loop over constant bounds, unrolled for small shapes.

   std has no matrix: bench/matrix.cpp compares with nested loops over a row-major array, and
   the inverse with the closed form by cofactors, which neither pivots nor detects a singular
   matrix. */

#ifndef ca_collections_matrix_matrix_hpp
#define ca_collections_matrix_matrix_hpp

#include "1-primitives/integers/usz.hpp"
#include "1-primitives/math/isclose.hpp"
#include "1-primitives/math/isfinite.hpp"
#include "1-primitives/math/sqrt.hpp"
#include "1-primitives/traits/is_arithmetic.hpp"
#include "1-primitives/traits/is_const.hpp"
#include "1-primitives/traits/is_convertible.hpp"
#include "1-primitives/traits/is_floating_point.hpp"
#include "1-primitives/traits/is_same.hpp"
#include "1-primitives/traits/is_volatile.hpp"
#include "2-vocabulary/impl/access.hpp"
#include "2-vocabulary/nullopt.hpp"
#include "2-vocabulary/optional.hpp"
#include "5-collections/format/format_to.hpp"
#include "5-collections/format/is_displayable.hpp"
#include "5-collections/format/text_writer.hpp"
#include "5-collections/matrix/impl/eliminate.hpp"
#include "5-collections/matrix/impl/invert.hpp"
#include "5-collections/matrix/matrix_order.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- MATRIX -------------------------------------------------------------

	/* @DOC R rows and C columns of numbers held in the object itself; ca::vector<T, N>, a matrix of
	   one column, is the vector. Written row by row (`ca::matrix<float, 2, 2> m{1, 2, 3, 4}` has
	   1, 2 on its first row), stored column after column, as GPUs read it, or row after row with
	   Order ca::matrix_order::row_major; every operation gives the same values either way. `a * b` is the matrix product, so m * v transforms the column v. Zero when
	   default-constructed; trivially copyable; constexpr but for the lengths. operator[] traps
	   out of range, get allows the doubt; what may have no answer (inverse, solve, normalized)
	   is an optional. */
	template <typename T, ca::usz R, ca::usz C, ca::matrix_order Order = ca::matrix_order::column_major>
	class matrix final {


		// -- friends --------------------------------------------------------

			template <typename U, ca::usz M, ca::usz N, ca::matrix_order O>
			friend class ca::matrix;


		private:

			// -- private types ----------------------------------------------

			using self = ca::matrix<T, R, C, Order>;


		public:

			// -- public types -----------------------------------------------

			using value_type      = T;
			using size_type       = ca::usz;
			using reference       = T&;
			using const_reference = const T&;
			using pointer         = T*;
			using const_pointer   = const T*;

			/* @DOC What *this times a C by K matrix stored in Other is. */
			template <ca::usz K, ca::matrix_order Other>
			using product = ca::matrix<T, R, K, K == 1U ? Other : Order>;


			// -- public constants -------------------------------------------

			/* @DOC Number of rows. */
			static constexpr ca::usz ROWS = R;

			/* @DOC Number of columns. */
			static constexpr ca::usz COLUMNS = C;

			/* @DOC Number of elements. */
			static constexpr ca::usz SIZE = R * C;

			/* @DOC How data() is laid out. */
			static constexpr ca::matrix_order ORDER = Order;

			/* @DOC No pointer into itself: containers move it with memcpy. */
			static constexpr bool TRIVIALLY_RELOCATABLE = true;


		private:

			// -- private members --------------------------------------------

			T _values[R * C];


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC Every element zero. */
			constexpr matrix(void) noexcept
			: _values{} {
			}

			/* @DOC The elements from values, row by row; exactly R * C of them. */
			template <typename... U>
			requires (sizeof...(U) == R * C && (... && ca::is_convertible<U, T>))
			explicit(R * C == 1U) constexpr matrix(const U... values) noexcept
			: _values{} {

				const T written[R * C] = {static_cast<T>(values)...};
				for (ca::usz c = 0U; c < C; ++c)
					for (ca::usz r = 0U; r < R; ++r)
						_values[self::_offset(r, c)] = written[r * C + c];
			}

			/* @DOC The same matrix stored in the other order. */
			template <ca::matrix_order Other>
			requires (Other != Order)
			explicit constexpr matrix(const ca::matrix<T, R, C, Other>& other) noexcept
			: _values{} {
				for (ca::usz c = 0U; c < C; ++c)
					for (ca::usz r = 0U; r < R; ++r)
						_values[self::_offset(r, c)] = other._values[other._offset(r, c)];
			}

			/* @DOC Ones on the diagonal, zeros elsewhere. */
			[[nodiscard]] static constexpr auto identity(void) noexcept -> self requires (R == C) {

				self result{};
				for (ca::usz i = 0U; i < R; ++i)
					result._values[i * R + i] = T{1};
				return result;
			}

			/* @DOC Every element value. */
			[[nodiscard]] static constexpr auto filled(const T value) noexcept -> self {

				self result{};
				for (T& element : result._values)
					element = value;
				return result;
			}


			// -- accessors --------------------------------------------------

			/* @DOC The R * C elements, in Order. */
			[[nodiscard]] constexpr auto data(void) noexcept -> T* {
				return _values;
			}

			[[nodiscard]] constexpr auto data(void) const noexcept -> const T* {
				return _values;
			}


			// -- element access ---------------------------------------------

			/* @DOC The element at a row and a column. Traps out of range, in every build. */
			[[nodiscard]] constexpr auto operator[](const ca::usz r, const ca::usz c) noexcept -> T& {

				self::_expect(r < R && c < C);
				return _values[self::_offset(r, c)];
			}

			[[nodiscard]] constexpr auto operator[](const ca::usz r, const ca::usz c) const noexcept -> const T& {

				self::_expect(r < R && c < C);
				return _values[self::_offset(r, c)];
			}

			/* @DOC The element at index of a single column or row. Traps out of range, in every
			   build. */
			[[nodiscard]] constexpr auto operator[](const ca::usz index) noexcept -> T& requires (R == 1U || C == 1U) {

				self::_expect(index < R * C);
				return _values[index];
			}

			[[nodiscard]] constexpr auto operator[](const ca::usz index) const noexcept -> const T& requires (R == 1U || C == 1U) {

				self::_expect(index < R * C);
				return _values[index];
			}

			/* @DOC The element at a row and a column, or nothing out of range. */
			[[nodiscard]] constexpr auto get(const ca::usz r, const ca::usz c) noexcept -> ca::optional<T&> {

				if (r >= R || c >= C)
					return ca::nullopt;
				return ca::optional<T&>{_values[self::_offset(r, c)]};
			}

			[[nodiscard]] constexpr auto get(const ca::usz r, const ca::usz c) const noexcept -> ca::optional<const T&> {

				if (r >= R || c >= C)
					return ca::nullopt;
				return ca::optional<const T&>{_values[self::_offset(r, c)]};
			}

			/* @DOC A copy of one row. Traps out of range. */
			[[nodiscard]] constexpr auto row(const ca::usz index) const noexcept -> ca::matrix<T, 1U, C> {

				self::_expect(index < R);
				ca::matrix<T, 1U, C> result{};
				for (ca::usz c = 0U; c < C; ++c)
					result.data()[c] = _values[self::_offset(index, c)];
				return result;
			}

			/* @DOC A copy of one column. Traps out of range. */
			[[nodiscard]] constexpr auto column(const ca::usz index) const noexcept -> ca::matrix<T, R, 1U> {

				self::_expect(index < C);
				ca::matrix<T, R, 1U> result{};
				for (ca::usz r = 0U; r < R; ++r)
					result.data()[r] = _values[self::_offset(r, index)];
				return result;
			}


			// -- arithmetic -------------------------------------------------

			constexpr auto operator+=(const self& other) noexcept -> self& {

				for (ca::usz i = 0U; i < R * C; ++i)
					_values[i] = static_cast<T>(_values[i] + other._values[i]);
				return *this;
			}

			constexpr auto operator-=(const self& other) noexcept -> self& {

				for (ca::usz i = 0U; i < R * C; ++i)
					_values[i] = static_cast<T>(_values[i] - other._values[i]);
				return *this;
			}

			constexpr auto operator*=(const T factor) noexcept -> self& {

				for (T& element : _values)
					element = static_cast<T>(element * factor);
				return *this;
			}

			constexpr auto operator*=(const self& other) noexcept -> self& requires (R == C) {
				return *this = *this * other;
			}

			constexpr auto operator/=(const T divisor) noexcept -> self& requires ca::is_floating_point<T> {

				for (T& element : _values)
					element /= divisor;
				return *this;
			}

			[[nodiscard]] constexpr auto operator-(void) const noexcept -> self {

				self result{};
				for (ca::usz i = 0U; i < R * C; ++i)
					result._values[i] = static_cast<T>(-_values[i]);
				return result;
			}

			[[nodiscard]] friend constexpr auto operator+(self a, const self& b) noexcept -> self {
				return a += b;
			}

			[[nodiscard]] friend constexpr auto operator-(self a, const self& b) noexcept -> self {
				return a -= b;
			}

			[[nodiscard]] friend constexpr auto operator*(self a, const T factor) noexcept -> self {
				return a *= factor;
			}

			[[nodiscard]] friend constexpr auto operator*(const T factor, self a) noexcept -> self {
				return a *= factor;
			}

			[[nodiscard]] friend constexpr auto operator/(self a, const T divisor) noexcept -> self requires ca::is_floating_point<T> {
				return a /= divisor;
			}

			/* @DOC The matrix product, of matrices in any order: stored as *this, except that a column
			   stays in the order of other, so a matrix by a ca::vector is a ca::vector. */
			template <ca::usz K, ca::matrix_order Other>
			[[nodiscard]] constexpr auto operator*(const ca::matrix<T, C, K, Other>& other) const noexcept -> product<K, Other> {

				constexpr bool by_columns = Order == ca::matrix_order::column_major && R >= 4U;
				constexpr bool by_rows = Order == ca::matrix_order::row_major && Other == ca::matrix_order::row_major && K >= 4U;
				constexpr ca::usz lines = by_rows ? R : K;
				constexpr ca::usz width = by_rows ? K : R;
				product<K, Other> result{};
				for (ca::usz line = 0U; line < lines; ++line) {
					if constexpr (by_columns || by_rows) {
						T sums[width] = {};
						for (ca::usz k = 0U; k < C; ++k) {
							const T weight = by_rows ? _values[line * C + k] : other._values[other._offset(k, line)];
							const T* const added = by_rows ? other._values + k * K : _values + k * R;
							for (ca::usz i = 0U; i < width; ++i)
								sums[i] = static_cast<T>(sums[i] + added[i] * weight);
						}
						for (ca::usz i = 0U; i < width; ++i)
							result._values[by_rows ? result._offset(line, i) : result._offset(i, line)] = sums[i];
					} else {
						for (ca::usz r = 0U; r < R; ++r) {
							T sum{};
							for (ca::usz k = 0U; k < C; ++k)
								sum = static_cast<T>(sum + _values[self::_offset(r, k)] * other._values[other._offset(k, line)]);
							result._values[result._offset(r, line)] = sum;
						}
					}
				}
				return result;
			}

			/* @DOC Whether every element is equal; rounded results rather compare with isclose. */
			[[nodiscard]] constexpr auto operator==(const self& other) const noexcept -> bool {

				for (ca::usz i = 0U; i < R * C; ++i)
					if (!(_values[i] == other._values[i]))
						return false;
				return true;
			}


			// -- methods ----------------------------------------------------

			/* @DOC Whether every element is ca::math::isclose to the other's. absolute is 1e-9 by
			   default, 1e-5 for float, so a rounded zero is close to zero. */
			[[nodiscard]] constexpr auto isclose(const self& other, const T relative = self::TOLERANCE, const T absolute = self::TOLERANCE) const noexcept -> bool requires ca::is_floating_point<T> {

				for (ca::usz i = 0U; i < R * C; ++i)
					if (!ca::math::isclose(_values[i], other._values[i], relative, absolute))
						return false;
				return true;
			}

			/* @DOC Rows and columns exchanged. */
			[[nodiscard]] constexpr auto transposed(void) const noexcept -> ca::matrix<T, C, R, Order> {

				ca::matrix<T, C, R, Order> result{};
				for (ca::usz c = 0U; c < C; ++c)
					for (ca::usz r = 0U; r < R; ++r)
						result._values[result._offset(c, r)] = _values[self::_offset(r, c)];
				return result;
			}

			/* @DOC The product element by element. */
			[[nodiscard]] constexpr auto hadamard(const self& other) const noexcept -> self {

				self result{};
				for (ca::usz i = 0U; i < R * C; ++i)
					result._values[i] = static_cast<T>(_values[i] * other._values[i]);
				return result;
			}

			/* @DOC The sum of the diagonal. */
			[[nodiscard]] constexpr auto trace(void) const noexcept -> T requires (R == C) {

				T sum{};
				for (ca::usz i = 0U; i < R; ++i)
					sum = static_cast<T>(sum + _values[i * R + i]);
				return sum;
			}

			/* @DOC The determinant, by elimination with partial pivoting; 0 for a matrix found
			   singular. Rounding can leave a singular matrix a tiny determinant, and tiny elements
			   underflow a regular one's to 0: inverse() is what tells whether there is one. */
			[[nodiscard]] constexpr auto determinant(void) const noexcept -> T requires (R == C && ca::is_floating_point<T>) {

				self reduced{*this};
				T none[1] = {};
				T result{};
				static_cast<void>(ca::impl::eliminate<R, 0U>(reduced._values, none, result));
				return result;
			}

			/* @DOC The x for which *this * x is right, for each column of right. Nothing when *this is
			   singular or the solution is not finite. A matrix singular but for rounding still gives a
			   (meaningless, large) solution. */
			template <ca::usz K, ca::matrix_order Other>
			[[nodiscard]] constexpr auto solve(const ca::matrix<T, R, K, Other>& right) const noexcept -> ca::optional<ca::matrix<T, R, K, Other>> requires (R == C && ca::is_floating_point<T>) {

				ca::matrix<T, R, C> reduced{*this};
				ca::matrix<T, R, K> solution{right};
				T ignored{};
				if (!ca::impl::eliminate<R, K>(reduced._values, solution.data(), ignored))
					return ca::nullopt;
				ca::impl::substitute<R, K>(reduced._values, solution.data());
				if (!solution._is_finite())
					return ca::nullopt;
				return ca::matrix<T, R, K, Other>{solution};
			}

			/* @DOC The matrix whose product with *this is the identity; nothing as solve. To solve one
			   system, solve is faster and closer. */
			[[nodiscard]] constexpr auto inverse(void) const noexcept -> ca::optional<self> requires (R == C && ca::is_floating_point<T>) {

				self reduced{*this};
				self result{self::identity()};
				if (!ca::impl::invert<R>(reduced._values, result._values) || !result._is_finite())
					return ca::nullopt;
				return result;
			}

			/* @DOC The sum of the products of the elements of two columns (or rows). */
			[[nodiscard]] constexpr auto dot(const self& other) const noexcept -> T requires (R == 1U || C == 1U) {

				T sum{};
				for (ca::usz i = 0U; i < R * C; ++i)
					sum = static_cast<T>(sum + _values[i] * other._values[i]);
				return sum;
			}

			/* @DOC The cross product of two columns of 3, by the right-hand rule. */
			[[nodiscard]] constexpr auto cross(const self& other) const noexcept -> self requires (R == 3U && C == 1U) {
				return self{
					_values[1] * other._values[2] - _values[2] * other._values[1],
					_values[2] * other._values[0] - _values[0] * other._values[2],
					_values[0] * other._values[1] - _values[1] * other._values[0]
				};
			}

#if ca_math_exact_available()

			/* @DOC The Euclidean length of a column (or row). The squares are summed as they are:
			   infinite past the square root of the type's maximum (1.8e19 for float). */
			[[nodiscard]] auto length(void) const noexcept -> T requires ((R == 1U || C == 1U) && ca::is_floating_point<T>) {
				return ca::math::sqrt(this->dot(*this));
			}

			/* @DOC The same direction with length 1; nothing when length() is zero or not finite. */
			[[nodiscard]] auto normalized(void) const noexcept -> ca::optional<self> requires ((R == 1U || C == 1U) && ca::is_floating_point<T>) {

				const T size = this->length();
				if (!(size > T{0}) || !ca::math::isfinite(size))
					return ca::nullopt;
				return *this / size;
			}

#endif

			/* @DOC Writes [1, 2, 3] for a single column or row, [[1, 2], [3, 4]] row by row for the
			   others. */
			auto display(ca::text_writer& out) const noexcept -> void requires ca::is_displayable<T> {

				constexpr bool nested = R != 1U && C != 1U;
				constexpr ca::usz lines = nested ? R : 1U;
				constexpr ca::usz width = R * C / lines;
				if constexpr (nested)
					out.put('[');
				for (ca::usz r = 0U; r < lines; ++r) {
					out.put(r == 0U ? ca::sv::str{"["} : ca::sv::str{", ["});
					for (ca::usz c = 0U; c < width; ++c) {
						if (c != 0U)
							out.put(ca::sv::str{", "});
						static_cast<void>(ca::format_to(out, "{}", _values[nested ? self::_offset(r, c) : c]));
					}
					out.put(']');
				}
				if constexpr (nested)
					out.put(']');
			}


		private:

			// -- private constants ------------------------------------------

			static constexpr T TOLERANCE = static_cast<T>(sizeof(T) == 4U ? 1e-5L : 1e-9L);


			// -- private methods --------------------------------------------

			[[nodiscard]] static constexpr auto _offset(const ca::usz r, const ca::usz c) noexcept -> ca::usz {
				return Order == ca::matrix_order::column_major ? c * R + r : r * C + c;
			}

			[[nodiscard]] constexpr auto _is_finite(void) const noexcept -> bool {

				bool finite = true;
				for (const T& element : _values)
					finite = finite & ca::math::isfinite(element);
				return finite;
			}

			static constexpr auto _expect(const bool inside) noexcept -> void {
				if (!inside) [[unlikely]]
					ca::impl::index_out_of_bounds();
			}


			// -- assertions -------------------------------------------------

			static_assert(ca::is_arithmetic<T> && !ca::is_const<T> && !ca::is_volatile<T> && !ca::is_same<T, bool>,
				"ca::matrix<T, R, C>: T must be a number");
			static_assert(R != 0U && C != 0U, "ca::matrix<T, R, C>: at least one row and one column");

	}; // class matrix

} // namespace ca

#endif // ca_collections_matrix_matrix_hpp
