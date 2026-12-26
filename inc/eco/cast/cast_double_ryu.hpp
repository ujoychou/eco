#pragma once
/*******************************************************************************
@ name
    cast_double_ryu.hpp

@ function
    Ryu algorithm: convert an IEEE 754 double to the shortest decimal that is
    rounded back to the same double. It is the kernel of eco::double_to_string
    if "eco_ryu" is defined.

@ reference
    Ulf Adams, "Ryu: Fast Float-to-String Conversion", PLDI 2018.
    https://dl.acm.org/doi/10.1145/3192366.3192369
    https://github.com/ulfjack/ryu (the reference implementation, d2s.c).

@ note
    See cast_float_ryu.hpp for the differences from the reference.

@ license
    Derived from https://github.com/ulfjack/ryu, Copyright 2018 Ulf Adams,
    used under the Boost Software License 1.0, see LICENSE-THIRD-PARTY.

--------------------------------------------------------------------------------
@ [2026-10-23] ujoy created
@ [2026-12-25] ujoy reorganized: shared table, shared steps.

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/cast/cast_float_ryu.hpp>


eco_namespace(eco);
eco_namespace(ryu_detail);
////////////////////////////////////////////////////////////////////////////////
class double_to_decimal
{
    typedef eco::ieee_754<double> ieee_754_t;
    typedef eco::ieee_754_value<double> value_t;

public:
    struct result
    {
        uint64_t mantissa;
        int32_t  exponent;
    };

    static inline decimal cast(double value)
    {
        const value_t v(value);
        decimal d = decimal::special(v);
        if (eco_likely(d.kind == decimal_kind::finite))
        {
            result r;
            if (!d2d_small_int(v.f, static_cast<uint32_t>(v.e), r))
            {
                r = d2d(v.f, static_cast<uint32_t>(v.e));
            }
            d.mantissa = r.mantissa;
            d.exponent = r.exponent;
        }
        return d;
    }

    // An integer in [1, 2^53) is its own decimal, return false if the value
    // isn't such an integer.
    static inline bool d2d_small_int(
        uint64_t mantissa, uint32_t exponent, result& r)
    {
        r.exponent = 0;
        return eco::cast_detail::small_integer<double>(
            mantissa, exponent, r.mantissa);
    }

    // Kernel: the explicit bits of mantissa and the biased exponent of a
    // finite and non-zero double.
    static inline result d2d(uint64_t mantissa, uint32_t exponent)
    {
        const binary_interval<double> b(mantissa, exponent);

        // Step 3: convert to a decimal power base.
        decimal_interval<uint64_t> d;
        int32_t e10;
        if (b.e >= 0)
        {
            // max(0, log10_pow2(e) - 1)
            const uint32_t q = log10_pow2(b.e) - (b.e > 3);
            e10 = static_cast<int32_t>(q);
            const uint128 mul = pow5_inv(q);
            const int32_t j = e10 - b.e + pow5_bitcount + pow5_bits(e10) - 1;
            d.vr = mul_shift(b.mv, mul, j);
            d.vp = mul_shift(b.mp, mul, j);
            d.vm = mul_shift(b.mm, mul, j);
            if (q <= 21)
            {
                // only one of mp, mv and mm can be a multiple of 5.
                if (b.mv % 5 == 0)
                {
                    d.vr_zeros = multiple_of_pow5(b.mv, q);
                }
                else if (b.accept_bounds)
                {
                    d.vm_zeros = multiple_of_pow5(b.mm, q);
                }
                else
                {
                    d.vp -= multiple_of_pow5(b.mp, q);
                }
            }
        }
        else
        {
            // max(0, log10_pow5(-e) - 1)
            const uint32_t q = log10_pow5(-b.e) - (-b.e > 1);
            e10 = static_cast<int32_t>(q) + b.e;
            const int32_t i = -e10;
            const uint128 mul = pow5(i);
            const int32_t j =
                static_cast<int32_t>(q) - (pow5_bits(i) - pow5_bitcount);
            d.vr = mul_shift(b.mv, mul, j);
            d.vp = mul_shift(b.mp, mul, j);
            d.vm = mul_shift(b.mm, mul, j);
            if (q <= 1)
            {
                // mv has 2 trailing 0 bits, mp has 1, mm has 1 if mm_even.
                d.vr_zeros = true;
                if (b.accept_bounds) { d.vm_zeros = b.mm_even; }
                else                 { --d.vp; }
            }
            else if (q < 63)
            {
                d.vr_zeros = multiple_of_pow2(b.mv, q);
            }
        }

        // Step 4: find the shortest decimal in the interval.
        result r;
        r.mantissa = d.shortest(b.accept_bounds);
        r.exponent = e10 + d.removed;
        return r;
    }

private:
    // bits of the multipliers.
    enum { pow5_bitcount = 125 };

    static inline uint128 load(int32_t q)
    {
        const uint64_t* p = pow5_table::get(q);
        return (static_cast<uint128>(p[0]) << 64) | p[1];
    }
    // [2^k / 5^q] + 1, q in [0, 341].
    static inline uint128 pow5_inv(uint32_t q)
    {
        // 5^0 is a power of two, it has one bit more than the others.
        return eco_unlikely(q == 0)
            ? (static_cast<uint128>(1) << pow5_bitcount) + 1
            : (load(-static_cast<int32_t>(q)) >> 3) + 1;
    }
    // [5^i / 2^k], i in [0, 325].
    static inline uint128 pow5(int32_t i)
    {
        return load(i) >> 3;
    }

    // (m * mul) >> j, m has 55 bits and j is in [113, 122]: the result fits in
    // 64 bits.
    static inline uint64_t mul_shift(uint64_t m, uint128 mul, int32_t j)
    {
        const uint64_t low =
            eco::cast_detail::mul_high(m, static_cast<uint64_t>(mul));
        const uint128 high =
            static_cast<uint128>(m) * static_cast<uint64_t>(mul >> 64);
        return static_cast<uint64_t>((high + low) >> (j - 64));
    }
};


////////////////////////////////////////////////////////////////////////////////
// A double that is exactly a float is cast as float, so that a float that was
// promoted to double keeps its short decimal: double(0.1f) is 0.1. The decimal
// may not be rounded back to the same double.
class number_to_decimal
{
public:
    static inline decimal cast(double value)
    {
        return is_float_value(value)
            ? float_to_decimal::cast(value) : double_to_decimal::cast(value);
    }

    // compare the bits: nan and -0.0 are handled too.
    static inline bool is_float_value(double value)
    {
        const double v = static_cast<double>(static_cast<float>(value));
        return eco::bit_cast<uint64_t>(v) == eco::bit_cast<uint64_t>(value);
    }
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(ryu_detail);
eco_namespace_end(eco);
