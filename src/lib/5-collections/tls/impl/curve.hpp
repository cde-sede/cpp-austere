#ifndef ca_collections_tls_impl_curve_hpp
#define ca_collections_tls_impl_curve_hpp

#include "1-primitives/integers/byte.hpp"
#include "1-primitives/integers/u64.hpp"
#include "1-primitives/integers/usz.hpp"
#include "1-primitives/memory/wipe_bytes.hpp"
#include "5-collections/tls/impl/modulus.hpp"


// -- CA TLS IMPL NAMESPACE --------------------------------------------------

namespace ca::tls::impl {


	// -- CURVE POINT --------------------------------------------------------

	/* @DOC A point of a curve in projective coordinates, in Montgomery form: (x / z, y / z), or
	   the point at infinity when z is zero. */
	template <ca::usz N>
	struct curve_point final {
			using self = ca::tls::impl::curve_point<N>;

			ca::tls::impl::residue<N> _x;
			ca::tls::impl::residue<N> _y;
			ca::tls::impl::residue<N> _z;
	}; // struct curve_point


	// -- CURVE --------------------------------------------------------------

	/* @DOC A curve y^2 = x^3 - 3 x + b over a prime field of N limbs, of prime order: P-256, P-384.
	   Sums and doubles are by the complete formulas of Renes, Costello and Batina (algorithms 4
	   and 6): one sequence of operations for every pair of points, the same point twice and the
	   point at infinity included. multiply does four doubles and one sum per four bits of the
	   scalar, the sum's operand read from all sixteen it can be: its time depends on N alone. */
	template <ca::usz N>
	class curve final {


		private:

			// -- private types ----------------------------------------------

			  using self = ca::tls::impl::curve<N>;
			using number = ca::tls::impl::residue<N>;
			 using point = ca::tls::impl::curve_point<N>;


			// -- private members --------------------------------------------

			ca::tls::impl::modulus<N> _field;
			ca::tls::impl::modulus<N> _order;
			number _b;
			point _base;


		public:

			// -- public lifecycle -------------------------------------------

			/* @DOC From the field's prime, the order, b and the base point, plain numbers. */
			constexpr curve(const number& prime, const number& order, const number& b, const number& x, const number& y) noexcept
			: _field{prime}, _order{order}, _b{}, _base{} {

				_field.enter(_b, b);
				_field.enter(_base._x, x);
				_field.enter(_base._y, y);
				_base._z = _field.one();
			}


			// -- accessors --------------------------------------------------

			[[nodiscard]] constexpr auto field(void) const noexcept -> const ca::tls::impl::modulus<N>& {
				return _field;
			}

			[[nodiscard]] constexpr auto order(void) const noexcept -> const ca::tls::impl::modulus<N>& {
				return _order;
			}

			[[nodiscard]] constexpr auto base(void) const noexcept -> const point& {
				return _base;
			}


			// -- methods ----------------------------------------------------

			/* @DOC p + q. */
			constexpr auto add(point& out, const point& p, const point& q) const noexcept -> void {

				const ca::tls::impl::modulus<N>& f = _field;
				number t0;
				number t1;
				number t2;
				number t3;
				number t4;
				number x3;
				number y3;
				number z3;
				f.multiply(t0, p._x, q._x);
				f.multiply(t1, p._y, q._y);
				f.multiply(t2, p._z, q._z);
				f.add(t3, p._x, p._y);
				f.add(t4, q._x, q._y);
				f.multiply(t3, t3, t4);
				f.add(t4, t0, t1);
				f.subtract(t3, t3, t4);
				f.add(t4, p._y, p._z);
				f.add(x3, q._y, q._z);
				f.multiply(t4, t4, x3);
				f.add(x3, t1, t2);
				f.subtract(t4, t4, x3);
				f.add(x3, p._x, p._z);
				f.add(y3, q._x, q._z);
				f.multiply(x3, x3, y3);
				f.add(y3, t0, t2);
				f.subtract(y3, x3, y3);
				f.multiply(z3, _b, t2);
				f.subtract(x3, y3, z3);
				f.add(z3, x3, x3);
				f.add(x3, x3, z3);
				f.subtract(z3, t1, x3);
				f.add(x3, t1, x3);
				f.multiply(y3, _b, y3);
				f.add(t1, t2, t2);
				f.add(t2, t1, t2);
				f.subtract(y3, y3, t2);
				f.subtract(y3, y3, t0);
				f.add(t1, y3, y3);
				f.add(y3, t1, y3);
				f.add(t1, t0, t0);
				f.add(t0, t1, t0);
				f.subtract(t0, t0, t2);
				f.multiply(t1, t4, y3);
				f.multiply(t2, t0, y3);
				f.multiply(y3, x3, z3);
				f.add(y3, y3, t2);
				f.multiply(x3, t3, x3);
				f.subtract(x3, x3, t1);
				f.multiply(z3, t4, z3);
				f.multiply(t1, t3, t0);
				f.add(z3, z3, t1);
				out._x = x3;
				out._y = y3;
				out._z = z3;
			}

			/* @DOC p + p. */
			constexpr auto twice(point& out, const point& p) const noexcept -> void {

				const ca::tls::impl::modulus<N>& f = _field;
				number t0;
				number t1;
				number t2;
				number t3;
				number x3;
				number y3;
				number z3;
				f.multiply(t0, p._x, p._x);
				f.multiply(t1, p._y, p._y);
				f.multiply(t2, p._z, p._z);
				f.multiply(t3, p._x, p._y);
				f.add(t3, t3, t3);
				f.multiply(z3, p._x, p._z);
				f.add(z3, z3, z3);
				f.multiply(y3, _b, t2);
				f.subtract(y3, y3, z3);
				f.add(x3, y3, y3);
				f.add(y3, x3, y3);
				f.subtract(x3, t1, y3);
				f.add(y3, t1, y3);
				f.multiply(y3, x3, y3);
				f.multiply(x3, x3, t3);
				f.add(t3, t2, t2);
				f.add(t2, t2, t3);
				f.multiply(z3, _b, z3);
				f.subtract(z3, z3, t2);
				f.subtract(z3, z3, t0);
				f.add(t3, z3, z3);
				f.add(z3, z3, t3);
				f.add(t3, t0, t0);
				f.add(t0, t3, t0);
				f.subtract(t0, t0, t2);
				f.multiply(t0, t0, z3);
				f.add(y3, y3, t0);
				f.multiply(t0, p._y, p._z);
				f.add(t0, t0, t0);
				f.multiply(z3, t0, z3);
				f.subtract(x3, x3, z3);
				f.multiply(z3, t0, t1);
				f.add(z3, z3, z3);
				f.add(z3, z3, z3);
				out._x = x3;
				out._y = y3;
				out._z = z3;
			}

			/* @DOC scalar, a plain number, times p. */
			auto multiply(point& out, const number& scalar, const point& p) const noexcept -> void {

				point table[16];
				table[0]._x = number{};
				table[0]._y = _field.one();
				table[0]._z = number{};
				table[1] = p;
				for (ca::usz i = 2U; i < 16U; ++i)
					this->add(table[i], table[i - 1U], p);
				point sum = table[0];
				for (ca::usz digit = 16U * N; digit-- != 0U;) {
					for (int i = 0; i < 4; ++i)
						this->twice(sum, sum);
					const ca::u64 four = scalar._limbs[digit / 16U] >> (4U * (digit % 16U)) & 15U;
					point chosen = table[0];
					for (ca::u64 i = 1U; i < 16U; ++i) {
						const ca::u64 difference = i ^ four;
						const ca::u64 here = ((difference | (0U - difference)) >> 63U) - 1U;
						ca::tls::impl::modulus<N>::choose(chosen._x, chosen._x, table[i]._x, here);
						ca::tls::impl::modulus<N>::choose(chosen._y, chosen._y, table[i]._y, here);
						ca::tls::impl::modulus<N>::choose(chosen._z, chosen._z, table[i]._z, here);
					}
					this->add(sum, sum, chosen);
					ca::wipe_bytes(&chosen, sizeof(chosen));
				}
				out = sum;
				ca::wipe_bytes(table, sizeof(table));
				ca::wipe_bytes(&sum, sizeof(sum));
			}

			/* @DOC The point two coordinates of 8 N big-endian bytes each name; false when they are
			   not under the prime or not on the curve. */
			[[nodiscard]] auto read(point& out, const ca::byte* const bytes) const noexcept -> bool {

				number x;
				number y;
				if (!_field.read(x, bytes) || !_field.read(y, bytes + 8U * N))
					return false;
				_field.enter(out._x, x);
				_field.enter(out._y, y);
				out._z = _field.one();
				number left;
				number right;
				number three;
				_field.multiply(left, out._y, out._y);
				_field.multiply(right, out._x, out._x);
				_field.multiply(right, right, out._x);
				_field.add(three, out._x, out._x);
				_field.add(three, three, out._x);
				_field.subtract(right, right, three);
				_field.add(right, right, _b);
				return ca::tls::impl::modulus<N>::same(left, right) != 0U;
			}

			/* @DOC The plain coordinates of p; false, and zeros, for the point at infinity. */
			[[nodiscard]] auto coordinates(number& x, number& y, const point& p) const noexcept -> bool {

				number inverse;
				_field.invert(inverse, p._z);
				_field.multiply(x, p._x, inverse);
				_field.multiply(y, p._y, inverse);
				_field.leave(x, x);
				_field.leave(y, y);
				const bool finite = ca::tls::impl::modulus<N>::is_zero(p._z) == 0U;
				ca::wipe_bytes(&inverse, sizeof(inverse));
				return finite;
			}

	}; // class curve

} // namespace ca::tls::impl

#endif // ca_collections_tls_impl_curve_hpp
