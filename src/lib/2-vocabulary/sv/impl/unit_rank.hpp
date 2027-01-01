#ifndef ca_vocabulary_sv_impl_unit_rank_hpp
#define ca_vocabulary_sv_impl_unit_rank_hpp

#include "1-primitives/integers/u8.hpp"
#include "1-primitives/integers/uint_of.hpp"
#include "1-primitives/text/is_character.hpp"


// -- CA NAMESPACE -----------------------------------------------------------

namespace ca {


	// -- SV -----------------------------------------------------------------

	namespace sv {


		// -- UNIT RANK ------------------------------------------------------

		namespace impl {

			/* @DOC How common each byte is, 0 the rarest and 255 the commonest, over prose, source
			   code, markup and executables in equal parts: a space is 255, e 254, z 121, a
			   byte above 0x7F below 60. A guess that costs nothing when wrong but time. */
			inline constexpr ca::u8 UNIT_RANKS[256] = {
				245U, 181U, 156U, 149U, 154U, 146U, 135U, 140U, 177U, 184U, 242U, 109U, 137U, 138U, 126U, 192U,
				160U, 107U, 115U,  59U,  84U,  80U,  75U,  61U, 128U,  67U,  47U,  37U,  76U,  45U, 116U, 155U,
				255U, 101U, 237U, 191U, 142U, 152U, 159U, 207U, 226U, 225U, 198U, 162U, 223U, 228U, 233U, 232U,
				224U, 218U, 212U, 199U, 197U, 195U, 194U, 186U, 188U, 193U, 214U, 179U, 239U, 229U, 240U,  97U,
				173U, 216U, 183U, 202U, 201U, 222U, 187U, 200U, 215U, 210U, 147U, 148U, 219U, 189U, 203U, 196U,
				204U, 104U, 208U, 206U, 217U, 182U, 166U, 164U, 169U, 157U, 131U, 178U, 172U, 180U,  82U, 231U,
				143U, 251U, 227U, 244U, 241U, 254U, 236U, 230U, 238U, 250U, 171U, 205U, 246U, 235U, 249U, 247U,
				243U, 175U, 248U, 253U, 252U, 234U, 213U, 209U, 211U, 221U, 165U, 145U, 121U, 150U,  90U,  81U,
				176U,  79U,  41U, 168U, 158U, 174U,  89U,  58U, 108U, 190U,   1U, 185U,  68U, 167U,  63U,  56U,
				127U,   7U,  15U,  43U,  72U,  77U,  16U,  18U, 144U, 136U,  12U,  14U,  34U,  64U,   9U,  29U,
				 98U,   0U,   5U,  13U,  22U,  27U,   3U,  10U,  87U,   6U,  11U,  17U,  23U,  30U,   2U,  28U,
				 99U,   8U,   4U,  21U,  26U,  73U, 132U,  60U, 123U,  50U,  91U,  36U,  46U,  92U, 119U, 103U,
				163U, 120U, 124U, 129U, 102U,  57U, 110U, 134U, 122U,  93U,  42U,  25U,  52U,  31U,  39U,  44U,
				118U,  54U, 100U,  51U,  33U,  20U,  40U,  35U,  86U,  38U,  49U,  74U,  24U,  19U,  55U, 106U,
				117U,  48U, 161U,  32U,  62U,  88U,  70U,  78U, 170U, 151U,  53U, 111U,  94U,  69U,  71U,  95U,
				113U,  65U,  85U, 130U,  83U,  66U, 133U, 105U, 139U,  96U, 141U, 112U, 114U, 125U, 153U, 220U};

			/* @DOC How common unit is expected to be in a text, from UNIT_RANKS; a unit above 255
			   counts as rare. A search looks for the rarest unit of what it seeks. */
			template <ca::is_character C>
			[[nodiscard]] constexpr auto unit_rank(const C unit) noexcept -> ca::u8 {

				const auto value = static_cast<ca::uint_of<sizeof(C) * 8U>>(unit);
				return value < 256U ? ca::sv::impl::UNIT_RANKS[value] : ca::u8{0U};
			}

		} // namespace impl

	} // namespace sv

} // namespace ca

#endif // ca_vocabulary_sv_impl_unit_rank_hpp
