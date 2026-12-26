#pragma once
/*******************************************************************************
@ name
    cast_float_ryu.hpp

@ function
    Ryu algorithm: convert an IEEE 754 float to the shortest decimal that is
    rounded back to the same float. This file has the kernel of float (f2d)
    and the steps that are shared with double, see cast_double_ryu.hpp.

@ reference
    Ulf Adams, "Ryu: Fast Float-to-String Conversion", PLDI 2018.
    https://dl.acm.org/doi/10.1145/3192366.3192369
    https://github.com/ulfjack/ryu (the reference implementation, f2s.c).

@ note
    The algorithm and its results are the same as the reference, the code is
    reorganized:
    1. Only f2d/d2d are ported, eco::double_to_string writes the text.
    2. The tables of 5^i and 1/5^q are derived from the table that is shared
       by all the kernels (cast_decimal.hpp), there is no table of Ryu.
    3. Step 4 removes 8/4/2/1 digits at a time in the general case, instead of
       one digit at a time.

@ license
    Derived from https://github.com/ulfjack/ryu, Copyright 2018 Ulf Adams,
    used under the Boost Software License 1.0, see LICENSE-THIRD-PARTY.

--------------------------------------------------------------------------------
@ [2026-10-23] ujoy created
@ [2026-12-25] ujoy reorganized: shared table, shared steps.

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/prec.hpp>
#include <eco/type/number.hpp>
#include <eco/cast/cast_decimal.hpp>


eco_namespace(eco);
eco_namespace(ryu_detail);
////////////////////////////////////////////////////////////////////////////////
using eco::cast_detail::uint128;
using eco::cast_detail::decimal;
using eco::cast_detail::decimal_kind;
typedef eco::cast_detail::pow5_table<> pow5_table;

// floor(log10(2^e)), e in [0, 1650].
inline uint32_t log10_pow2(int32_t e)
{
    return (static_cast<uint32_t>(e) * 78913u) >> 18;
}
// floor(log10(5^e)), e in [0, 2620].
inline uint32_t log10_pow5(int32_t e)
{
    return (static_cast<uint32_t>(e) * 732923u) >> 20;
}
// bits of 5^e: ceil(log2(5^e)), and 1 if e = 0, e in [0, 3528].
inline int32_t pow5_bits(int32_t e)
{
    return static_cast<int32_t>(
        (static_cast<uint32_t>(e) * 1217359u) >> 19) + 1;
}

// whether value (!= 0) is a multiple of 5^p.
inline bool multiple_of_pow5(uint64_t value, uint32_t p)
{
    // value is a multiple of 5 if value * (1/5 mod 2^64) <= 2^64 / 5, and
    // the product is value / 5.
    for (; p > 0; --p)
    {
        value *= 0xCCCCCCCCCCCCCCCDull;
        if (value > 0x3333333333333333ull) { return false; }
    }
    return true;
}
// whether value is a multiple of 2^p, p in [0, 63].
inline bool multiple_of_pow2(uint64_t value, uint32_t p)
{
    return (value & ((uint64_t{1} << p) - 1)) == 0;
}


////////////////////////////////////////////////////////////////////////////////
// Step 1 and 2: decode a finite and non-zero number, all the decimals in the
// interval (mm, mp) * 2^e are rounded to it. Its value is mv * 2^e.
template<typename float_t>
struct binary_interval
{
    typedef eco::ieee_754<float_t> ieee_754_t;
    typedef typename ieee_754_t::uint_t uint_t;

    int32_t  e;
    uint_t   mv;
    uint_t   mp;
    uint_t   mm;
    bool     accept_bounds;     // the bounds belong to an even number
    bool     mm_even;           // mm has a trailing 0 bit

    inline binary_interval(uint_t mantissa, uint32_t exponent)
    {
        // 2 more bits for the bounds: they are halfway to the neighbours.
        const bool normal = (exponent != 0);
        const uint_t m2 = mantissa
            | static_cast<uint_t>(normal ? ieee_754_t::hide_f : 0);
        // the lower neighbour of 2^x is closer.
        mm_even = (mantissa != 0 || exponent <= 1);
        accept_bounds = (m2 & 1) == 0;
        e  = static_cast<int32_t>(normal ? exponent : 1)
            - ieee_754_t::bias_all - 2;
        mv = 4 * m2;
        mp = mv + 2;
        mm = mv - 1 - mm_even;
    }
};


////////////////////////////////////////////////////////////////////////////////
// Step 4: the bounds are scaled to decimal integers, remove the digits as long
// as there is still a decimal in [vm, vp], and round vr to the nearest one.
template<typename uint_t>
struct decimal_interval
{
    uint_t   vr;
    uint_t   vp;
    uint_t   vm;
    bool     vr_zeros   = false;    // the removed digits of vr are all 0
    bool     vm_zeros   = false;    // the removed digits of vm are all 0
    uint32_t last_digit = 0;        // the last removed digit of vr
    int32_t  removed    = 0;        // count of the removed digits

    // the shortest decimal: result * 10^removed.
    inline uint_t shortest(bool accept_bounds)
    {
        if (eco_likely(!vm_zeros && !vr_zeros))
        {
            // the common case. double: ~2 digits are removed on average.
            if (sizeof(uint_t) == 8) { shrink<100, 2>(); }
            while (shrink<10, 1>()) {}
            return vr + (vr == vm || last_digit >= 5);
        }

        // the general case: an exact decimal or an exact bound.
        while (shrink_exact<100000000, 8>()) {}
        shrink_exact<10000, 4>();
        shrink_exact<100, 2>();
        shrink_exact<10, 1>();
        if (vm_zeros)
        {
            while (trim_exact<100000000, 8>()) {}
            trim_exact<10000, 4>();
            trim_exact<100, 2>();
            trim_exact<10, 1>();
        }
        // round even if the exact number is ".....50..0".
        const bool tie = vr_zeros && last_digit == 5 && (vr & 1) == 0;
        return vr + ((vr == vm && (!accept_bounds || !vm_zeros))
            || (last_digit >= 5 && !tie));
    }

private:
    // remove n digits if they aren't necessary, pow = 10^n.
    template<uint32_t pow, int32_t n>
    inline bool shrink()
    {
        const uint_t p = vp / pow;
        const uint_t m = vm / pow;
        if (p <= m) { return false; }
        const uint_t r = vr / pow;
        last_digit = static_cast<uint32_t>(vr - r * pow) / (pow / 10);
        set(r, p, m, n);
        return true;
    }

    // same as shrink, and the trailing zeros are tracked.
    template<uint32_t pow, int32_t n>
    inline bool shrink_exact()
    {
        const uint_t p = vp / pow;
        const uint_t m = vm / pow;
        if (p <= m) { return false; }
        vm_zeros &= (vm == m * pow);
        remove_exact<pow, n>(p, m);
        return true;
    }

    // vm is accepted: remove its trailing zeros.
    template<uint32_t pow, int32_t n>
    inline bool trim_exact()
    {
        const uint_t m = vm / pow;
        if (vm != m * pow) { return false; }
        remove_exact<pow, n>(vp / pow, m);
        return true;
    }

    template<uint32_t pow, int32_t n>
    inline void remove_exact(uint_t p, uint_t m)
    {
        const uint_t   r = vr / pow;
        const uint32_t digits = static_cast<uint32_t>(vr - r * pow);
        vr_zeros &= (last_digit == 0);
        last_digit = digits / (pow / 10);
        // the digits behind the last one are removed before it.
        vr_zeros &= (digits == last_digit * (pow / 10));
        set(r, p, m, n);
    }

    inline void set(uint_t r, uint_t p, uint_t m, int32_t n)
    {
        vr = r;
        vp = p;
        vm = m;
        removed += n;
    }
};


////////////////////////////////////////////////////////////////////////////////
class float_to_decimal
{
    typedef eco::ieee_754_value<float> value_t;

public:
    struct result
    {
        uint32_t mantissa;
        int32_t  exponent;
    };

    static inline decimal cast(float value)
    {
        const value_t v(value);
        decimal d = decimal::special(v);
        if (eco_likely(d.kind == decimal_kind::finite))
        {
            const result r = f2d(
                static_cast<uint32_t>(v.f), static_cast<uint32_t>(v.e));
            d.mantissa = r.mantissa;
            d.exponent = r.exponent;
        }
        return d;
    }

    // the value is narrowed to float.
    static inline decimal cast(double value)
    {
        return cast(static_cast<float>(value));
    }

    // Kernel: the explicit bits of mantissa and the biased exponent of a
    // finite and non-zero float.
    static inline result f2d(uint32_t mantissa, uint32_t exponent)
    {
        const binary_interval<float> b(mantissa, exponent);

        // Step 3: convert to a decimal power base.
        decimal_interval<uint32_t> d;
        int32_t e10;
        if (b.e >= 0)
        {
            const uint32_t q = log10_pow2(b.e);
            e10 = static_cast<int32_t>(q);
            const uint64_t mul = pow5_inv(q);
            const int32_t j = shift_inv(b.e, q);
            d.vr = mul_shift(b.mv, mul, j);
            d.vp = mul_shift(b.mp, mul, j);
            d.vm = mul_shift(b.mm, mul, j);
            if (q != 0 && (d.vp - 1) / 10 <= d.vm / 10)
            {
                // step 4 may remove no digit, but it needs the last removed
                // one. (The scale "q - 1" for all would need 33 bits.)
                d.last_digit = mul_shift(b.mv,
                    pow5_inv(q - 1), shift_inv(b.e, q - 1)) % 10;
            }
            if (q <= 9)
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
            const uint32_t q = log10_pow5(-b.e);
            e10 = static_cast<int32_t>(q) + b.e;
            const int32_t i = -e10;
            const uint64_t mul = pow5(i);
            const int32_t j = shift_pow(q, i);
            d.vr = mul_shift(b.mv, mul, j);
            d.vp = mul_shift(b.mp, mul, j);
            d.vm = mul_shift(b.mm, mul, j);
            if (q != 0 && (d.vp - 1) / 10 <= d.vm / 10)
            {
                d.last_digit = mul_shift(b.mv,
                    pow5(i + 1), shift_pow(q - 1, i + 1)) % 10;
            }
            if (q <= 1)
            {
                // mv has 2 trailing 0 bits, mp has 1, mm has 1 if mm_even.
                d.vr_zeros = true;
                if (b.accept_bounds) { d.vm_zeros = b.mm_even; }
                else                 { --d.vp; }
            }
            else if (q < 31)
            {
                d.vr_zeros = multiple_of_pow2(b.mv, q - 1);
            }
        }

        // Step 4: find the shortest decimal in the interval.
        result r;
        r.mantissa = d.shortest(b.accept_bounds);
        r.exponent = e10 + d.removed;
        return r;
    }

private:
    // bits of the multipliers: the high 64 bits of the ones of double.
    enum { pow5_bitcount = 61 };

    // [2^k / 5^q] + 1, q in [0, 30].
    static inline uint64_t pow5_inv(uint32_t q)
    {
        // 5^0 is a power of two, it has one bit more than the others.
        return (q == 0) ? (uint64_t{1} << pow5_bitcount) + 1
            : (pow5_table::get(-static_cast<int32_t>(q))[0] >> 3) + 1;
    }
    // [5^i / 2^k], i in [0, 47].
    static inline uint64_t pow5(int32_t i)
    {
        return pow5_table::get(i)[0] >> 3;
    }

    static inline int32_t shift_inv(int32_t e2, uint32_t q)
    {
        const int32_t n = static_cast<int32_t>(q);
        return n - e2 + pow5_bitcount + pow5_bits(n) - 1;
    }
    static inline int32_t shift_pow(uint32_t q, int32_t i)
    {
        return static_cast<int32_t>(q) - (pow5_bits(i) - pow5_bitcount);
    }

    // (m * mul) >> j, m has 26 bits and j is in [54, 61] for all the floats:
    // m is shifted in advance, so that only the high 64 bits are necessary.
    static inline uint32_t mul_shift(uint32_t m, uint64_t mul, int32_t j)
    {
        return static_cast<uint32_t>(eco::cast_detail::mul_high(
            static_cast<uint64_t>(m) << 10, mul) >> (j - 54));
    }
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(ryu_detail);
eco_namespace_end(eco);
