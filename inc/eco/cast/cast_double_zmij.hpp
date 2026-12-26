#pragma once
/*******************************************************************************
@ name
    cast_double_zmij.hpp

@ function
    Zmij algorithm: convert an IEEE 754 float/double to the shortest decimal
    that is rounded back to the same number, and it is the nearest one if there
    are several. It is the default kernel of eco::double_to_string.

@ reference
    https://github.com/vitaut/zmij (the reference implementation, zmij.cc),
    based on Schubfach (Raffaello Giulietti), yy (Yaoyuan Guo) and xjb (Xiang
    JunBo).

@ note
    The algorithm and its results are the same as the reference, the code is
    reorganized:
    1. Only the kernel (to_decimal) is ported, eco::double_to_string writes the
       text.
    2. The table of 10^q is the one that is shared by all the kernels
       (cast_decimal.hpp), it is the only table: the exponent shift and the
       last digit are computed instead of being looked up.

@ license
    Derived from https://github.com/vitaut/zmij, Copyright (c) 2025 Victor
    Zverovich, used under the MIT License, see LICENSE-THIRD-PARTY.

--------------------------------------------------------------------------------
@ [2026-12-25] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/prec.hpp>
#include <eco/type/number.hpp>
#include <eco/cast/cast_decimal.hpp>


eco_namespace(eco);
eco_namespace(zmij_detail);
////////////////////////////////////////////////////////////////////////////////
using eco::cast_detail::uint128;
using eco::cast_detail::mul_high;
using eco::cast_detail::decimal;
using eco::cast_detail::decimal_kind;
typedef eco::cast_detail::pow5_table<> pow5_table;

// floor(log10(2^e)), e in [-1334, 2620].
inline int32_t log10_pow2(int32_t e)
{
    return (e * 315653) >> 20;
}
// floor(log10(3/4 * 2^e)), e in [-1334, 2620].
inline int32_t log10_pow2_irregular(int32_t e)
{
    return (e * 315653 - 131072) >> 20;
}
// floor(log2(10^e)), e in [-350, 350].
inline int32_t log2_pow10(int32_t e)
{
    return (e * 217707) >> 16;
}


////////////////////////////////////////////////////////////////////////////////
// The number m * 2^e is scaled by 10^q, so that its integer part is the
// shorter candidate (one digit less than the longest one), and the fraction
// decides the rest without any division by 10:
//
//      integer            c = integer.fraction            integer + 1
//    ────┼──────────────────*─────────────────────────────────┼────
//        d0            d1 │ u1                                u0
//
// 1. d0 or u0 is in the rounding interval [c - half_ulp, c + half_ulp]:
//    it is the shortest decimal.
// 2. otherwise one more digit is necessary: the nearest one of d1 and u1.
template<typename float_t>
class float_to_decimal
{
    typedef eco::ieee_754<float_t> ieee_754_t;
    typedef eco::ieee_754_value<float_t> value_t;
    enum { is_double = (sizeof(float_t) == 8) };

public:
    // number = (integer * 10 + digit) * 10^exponent. The last digit is kept
    // alone, so that the text writer doesn't have to divide by 10 again.
    struct result
    {
        uint64_t integer;
        uint32_t digit;         // [0, 9], or 0 if it isn't necessary
        int32_t  exponent;
    };

    static inline decimal cast(float_t value)
    {
        const value_t v(value);
        decimal d = decimal::special(v);
        if (eco_likely(d.kind == decimal_kind::finite))
        {
            const result r = shortest(v);
            d.mantissa = r.integer * 10 + r.digit;
            d.exponent = r.exponent;
        }
        return d;
    }

    // Kernel: v is finite and non-zero.
    static eco_inline_force result shortest(const value_t& v)
    {
        if (eco_likely(v.normal() && v.f != 0))
        {
            return regular(v.f | ieee_754_t::hide_f, v.e);
        }
        return shortest_rare(v.f, v.e);
    }

private:
    // subnormal and power of two.
    static eco_inline_never result shortest_rare(uint64_t f, int32_t e)
    {
        return (e == 0) ? regular(f, 1) : irregular(e);
    }

    // m * 2^(exponent - bias_all), the two neighbours are at the same distance.
    static eco_inline_force result regular(uint64_t m, int32_t exponent)
    {
        // the integer part of the product has 64 - extra bits at most.
        const int32_t extra = is_double ? 9 : 32;
        const int32_t e = exponent - ieee_754_t::bias_all;
        const int32_t e10 = log10_pow2(e);
        const int32_t shift = e + log2_pow10(-e10 - 1) + 1 + extra;
        const uint64_t* pow10 = pow5_table::get(-e10 - 1);
        const uint64_t even = 1 - (m & 1);  // the bounds are accepted if even
        m <<= shift;

        uint64_t integer;
        uint64_t digit;
        uint64_t up;
        uint64_t down;
        if (is_double)
        {
            // the high 128 bits of the 192 bit product.
            const uint128 p = static_cast<uint128>(pow10[0]) * m
                + mul_high(pow10[1], m);
            const uint64_t fraction = static_cast<uint64_t>(p >> extra);
            const uint64_t half_ulp = (pow10[0] >> (extra + 1 - shift)) + even;
            integer = static_cast<uint64_t>(p >> 64) >> extra;
            up   = fraction + half_ulp < fraction;
            down = half_ulp > fraction;
            // round(fraction * 10), and 2.5 is rounded to even.
            digit = static_cast<uint64_t>((static_cast<uint128>(fraction) * 10
                + ((uint64_t{1} << 63) + 6)) >> 64);
            digit -= (fraction == uint64_t{1} << 62);
        }
        else
        {
            // the high 64 bits of 10^q are enough, "+ 4" compensates for the
            // truncated fraction: it is verified with all the floats.
            const uint64_t p = mul_high(pow10[0], m);
            const uint32_t fraction = static_cast<uint32_t>(p);
            const uint32_t half_ulp = static_cast<uint32_t>(
                (pow10[0] >> (32 + extra + 1 - shift)) + even);
            integer = p >> extra;
            up   = static_cast<uint32_t>(fraction + half_ulp) < fraction;
            down = half_ulp > fraction;
            digit = (uint64_t{fraction} * 10 + ((uint64_t{1} << 31) + 4)) >> 32;
            digit -= (fraction == uint32_t{1} << 30);
        }
        return select(integer + up, digit, up | down, e10);
    }

    // 2^(exponent - bias_all) * hide_f: the lower neighbour is closer.
    static inline result irregular(int32_t exponent)
    {
        const int32_t e = exponent - ieee_754_t::bias_all;
        const int32_t e10 = log10_pow2_irregular(e);
        const int32_t shift = e + log2_pow10(-e10 - 1) + 1;     // [-2, 1]
        const uint64_t* pow10 = pow5_table::get(-e10 - 1);

        // the mantissa is a power of two: multiplying is shifting.
        const int32_t bits = shift + ieee_754_t::bits_f;
        const uint64_t fraction = (pow10[0] << bits)
            | (is_double ? pow10[1] >> (64 - bits) : 0);
        const uint64_t half_ulp = pow10[0] >> (1 - shift);
        const uint64_t integer = half_ulp >> (63 - ieee_754_t::bits_f);
        const uint64_t up   = half_ulp > ~fraction;
        const uint64_t down = (half_ulp >> 1) > fraction;

        // the nearest digit may be below the lower bound.
        const uint64_t digit = static_cast<uint64_t>(
            (static_cast<uint128>(fraction) * 10
                + ((uint64_t{1} << 63) - 1)) >> 64);
        const uint64_t lower = mul_high(fraction - (half_ulp >> 1), 10) + 1;
        return select(
            integer + up, digit < lower ? lower : digit, up | down, e10);
    }

    // shorter = 1: the last digit is '0'. It is a mask instead of a branch,
    // because it is unpredictable.
    static eco_inline_force result select(
        uint64_t integer, uint64_t digit, uint64_t shorter, int32_t e10)
    {
        result r;
        r.integer = integer;
        r.digit = static_cast<uint32_t>(digit & (shorter - 1));
        r.exponent = e10;
        return r;
    }
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(zmij_detail);
eco_namespace_end(eco);
