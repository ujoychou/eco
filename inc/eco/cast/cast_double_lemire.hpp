#pragma once
/*******************************************************************************
@ name
    cast_double_lemire.hpp

@ function
    Eisel-Lemire algorithm: convert a decimal "w * 10^q" to the nearest IEEE
    754 float/double (correctly rounded, ties to even). It is the kernel of
    eco::string_to_double, parsing the text is left to the caller.

@ reference
    Daniel Lemire, "Number Parsing at a Gigabyte per Second", Software:
    Practice and Experience 51 (8), 2021.
    Noble Mushtak, Daniel Lemire, "Fast Number Parsing Without Fallback",
    Software: Practice and Experience 53 (7), 2023.
    https://github.com/fastfloat/fast_float (the reference implementation).

@ note
    Requires a compiler with unsigned __int128 (GCC/Clang).
    The table of powers of five is shared with the other direction, see
    eco::cast_detail::pow5_table. fast_float rounds up the powers of
    q in [-27, -1], here they are corrected when the low bits are used.

--------------------------------------------------------------------------------
@ [2026-11-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/prec.hpp>
#include <eco/type/number.hpp>
#include <eco/cast/cast_decimal.hpp>
#include <cfloat>
#include <cstdint>
#include <cstring>


namespace eco {
namespace lemire_detail {
////////////////////////////////////////////////////////////////////////////////
// IEEE 754 format parameters of the algorithm.
template<typename float_t>
struct binary_format;

template<>
struct binary_format<double>
{
    typedef uint64_t uint_t;
    enum
    {
        mantissa_bits = 52,     // explicit bits of mantissa
        exponent_min  = -1023,  // exponent of the biased exponent 0
        exponent_inf  = 0x7FF,  // biased exponent of infinity
        // w * 10^q (w < 2^64) is zero if q < pow10_min, and it is infinity
        // if q > pow10_max.
        pow10_min     = -342,
        pow10_max     = 308,
        // w * 10^q can be a halfway of two floats only if q is in this range.
        tie_pow10_min = -4,
        tie_pow10_max = 23,
        // 10^q and all integers <= 2^exact_bits are exact floats.
        exact_pow10   = 22,
        exact_bits    = 53,
    };
    static inline double pow10(int64_t q)
    {
        static const double table[exact_pow10 + 1] = {
            1e0,  1e1,  1e2,  1e3,  1e4,  1e5,  1e6,  1e7,  1e8,  1e9,  1e10,
            1e11, 1e12, 1e13, 1e14, 1e15, 1e16, 1e17, 1e18, 1e19, 1e20, 1e21,
            1e22 };
        return table[q];
    }
};

template<>
struct binary_format<float>
{
    typedef uint32_t uint_t;
    enum
    {
        mantissa_bits = 23,
        exponent_min  = -127,
        exponent_inf  = 0xFF,
        pow10_min     = -64,
        pow10_max     = 38,
        tie_pow10_min = -17,
        tie_pow10_max = 10,
        exact_pow10   = 10,
        exact_bits    = 24,
    };
    static inline float pow10(int64_t q)
    {
        static const float table[exact_pow10 + 1] = {
            1e0f, 1e1f, 1e2f, 1e3f, 1e4f, 1e5f, 1e6f, 1e7f, 1e8f, 1e9f, 1e10f };
        return table[q];
    }
};


////////////////////////////////////////////////////////////////////////////////
// Unsigned big integer of the slow path: it only has the operations to
// compare "a * 10^x" with "b * 2^y".
class bigint
{
public:
    // 3072 bits: the slow path needs less than 2800 bits.
    enum { capacity = 96 };

    inline explicit bigint(uint64_t v) : m_size(0)
    {
        for (; v != 0; v >>= 32)
        {
            m_limb[m_size++] = static_cast<uint32_t>(v);
        }
    }

    // this = this * m + a
    inline void mul_add(uint32_t m, uint32_t a)
    {
        uint64_t carry = a;
        for (uint32_t i = 0; i < m_size; ++i)
        {
            carry += uint64_t{m_limb[i]} * m;
            m_limb[i] = static_cast<uint32_t>(carry);
            carry >>= 32;
        }
        if (carry != 0 && m_size < capacity)
        {
            m_limb[m_size++] = static_cast<uint32_t>(carry);
        }
    }

    // this = this * 5^n
    inline void mul_pow5(uint32_t n)
    {
        static const uint32_t pow5[14] = {
            1, 5, 25, 125, 625, 3125, 15625, 78125, 390625, 1953125, 9765625,
            48828125, 244140625, 1220703125 };
        for (; n > 13; n -= 13)
        {
            mul_add(pow5[13], 0);
        }
        mul_add(pow5[n], 0);
    }

    // this = this * 2^n
    inline void mul_pow2(uint32_t n)
    {
        mul_add(uint32_t{1} << (n % 32), 0);
        const uint32_t words = n / 32;
        if (words != 0 && m_size != 0 && m_size + words <= capacity)
        {
            memmove(m_limb + words, m_limb, m_size * sizeof(uint32_t));
            memset(m_limb, 0, words * sizeof(uint32_t));
            m_size += words;
        }
    }

    // return -1 (a < b), 0 (a == b), 1 (a > b).
    static inline int compare(const bigint& a, const bigint& b)
    {
        if (a.m_size != b.m_size)
        {
            return a.m_size < b.m_size ? -1 : 1;
        }
        for (uint32_t i = a.m_size; i-- > 0; )
        {
            if (a.m_limb[i] != b.m_limb[i])
            {
                return a.m_limb[i] < b.m_limb[i] ? -1 : 1;
            }
        }
        return 0;
    }

private:
    uint32_t m_limb[capacity];  // little endian, no leading zero limb
    uint32_t m_size;
};


////////////////////////////////////////////////////////////////////////////////
// Decimal to float/double: the result is the nearest float of the decimal,
// the halfway is rounded to even; it is zero if the decimal is too small, and
// it is infinity if the decimal is too large. The sign is left to the caller.
template<typename float_t>
class decimal_to_double
{
    static_assert(sizeof(unsigned __int128) == 16,
        "Eisel-Lemire requires a 128-bit integer type");
    typedef binary_format<float_t> format_t;
    typedef typename format_t::uint_t uint_t;
    typedef unsigned __int128 uint128;

public:
    // The decimal is w * 10^q, it has 19 digits at most: w is exact.
    static eco_inline_force float_t cast(uint64_t w, int64_t q)
    {
        // Clinger's fast path: w and 10^|q| are exact floats, so that one
        // multiply or divide is rounded correctly by the cpu.
        // FLT_EVAL_METHOD: the cpu must not compute in a higher precision.
        if (FLT_EVAL_METHOD == 0
            && (w >> format_t::exact_bits) == 0
            && q >= -format_t::exact_pow10 && q <= format_t::exact_pow10)
        {
            // signed integer is converted faster than unsigned integer.
            const float_t v = static_cast<float_t>(static_cast<int64_t>(w));
            return (q < 0) ? v / format_t::pow10(-q) : v * format_t::pow10(q);
        }
        return to_float(round(w, q));
    }

    // The decimal has more than 19 digits (leading zeros are included), the
    // text of its digits is [int_begin, int_end) + [frac_begin, frac_end),
    // and the exponent of its last digit is q.
    static eco_inline_never float_t cast(
        const char* int_begin, const char* int_end,
        const char* frac_begin, const char* frac_end, int64_t q)
    {
        // w: the first 19 significant digits, leading zeros don't count.
        const uint64_t w_min = 1000000000000000000ull;
        uint64_t w = 0;
        const char* c = int_begin;
        for (; c < int_end && w < w_min; ++c)
        {
            w = w * 10 + static_cast<uint32_t>(*c - '0');
        }
        // digits behind w
        int64_t rest = (int_end - c) + (frac_end - frac_begin);
        if (w < w_min)
        {
            for (c = frac_begin; c < frac_end && w < w_min; ++c)
            {
                w = w * 10 + static_cast<uint32_t>(*c - '0');
            }
            rest = frac_end - c;
        }
        if (rest == 0)
        {
            return cast(w, q);
        }

        // The decimal is in [w, w + 1) * 10^(q + rest): if both ends are
        // rounded to the same float, it is the result.
        uint_t lo = round(w, q + rest);
        const uint_t hi = round(w + 1, q + rest);
        if (lo != hi)
        {
            // "lo" and "hi" are neighbours, the halfway of them decides.
            const int cmp = compare_halfway(
                int_begin, int_end, frac_begin, frac_end, q, lo);
            if (cmp > 0 || (cmp == 0 && (lo & 1) != 0))
            {
                lo = hi;
            }
        }
        return to_float(lo);
    }

private:
    static inline float_t to_float(uint_t bits)
    {
        float_t v;
        memcpy(&v, &bits, sizeof(v));
        return v;
    }

    // floor(log2(10^q)) + 63, q in [-342, 308]: the shift of a negative
    // number isn't portable, so the product is biased by 2048 * 2^16.
    static inline int32_t log2_pow10(int32_t q)
    {
        return ((217706 * q + (2048 << 16)) >> 16) - 2048 + 63;
    }

    // the low 64 bits of 5^q in the table of fast_float: the reciprocals of
    // the exact powers (5^27 < 2^64) are rounded up, the others are truncated.
    static inline uint64_t pow5_low(int64_t q, uint64_t low)
    {
        return low + (q >= -27 && q < 0);
    }

    // Eisel-Lemire: round w * 10^q to the nearest float, return the bits of
    // the float. w is any 64 bit integer.
    static inline uint_t round(uint64_t w, int64_t q)
    {
        const uint_t infinity =
            static_cast<uint_t>(format_t::exponent_inf) << format_t::mantissa_bits;
        if (w == 0 || q < format_t::pow10_min)
        {
            return 0;
        }
        if (q > format_t::pow10_max)
        {
            return infinity;
        }

        // 1. normalize w: the highest bit is 1.
        const int32_t lz = static_cast<int32_t>(eco::clzll(w));
        w <<= lz;

        // 2. w * 5^q: the product of w and the high 64 bits of 5^q is enough
        // in most cases; or else its low bits are corrected with the low 64
        // bits of 5^q. The result always has enough exact bits (see paper 2).
        const uint64_t* pow5 =
            eco::cast_detail::pow5_table<>::get(static_cast<int32_t>(q));
        const uint128 first = static_cast<uint128>(w) * pow5[0];
        uint64_t high = static_cast<uint64_t>(first >> 64);
        uint64_t low = static_cast<uint64_t>(first);
        const uint64_t mask = ~uint64_t{0} >> (format_t::mantissa_bits + 3);
        if ((high & mask) == mask)
        {
            const uint64_t second = static_cast<uint64_t>(
                (static_cast<uint128>(w) * pow5_low(q, pow5[1])) >> 64);
            low += second;
            high += (low < second);
        }

        // 3. mantissa: the hidden bit + explicit bits + 1 bit to round.
        const int32_t upper = static_cast<int32_t>(high >> 63);
        const int32_t shift = upper + 64 - format_t::mantissa_bits - 3;
        uint64_t m = high >> shift;
        // biased binary exponent
        const int32_t e = log2_pow10(static_cast<int32_t>(q)) + upper - lz
            - format_t::exponent_min;

        // 4. subnormal: the mantissa has less bits, and no hidden bit.
        if (e <= 0)
        {
            if (-e + 1 >= 64)
            {
                return 0;
            }
            m >>= -e + 1;
            m += (m & 1);   // round, it may carry into the smallest normal
            return static_cast<uint_t>(m >> 1);
        }

        // 5. round: the halfway is rounded to even. It is a halfway only if
        // all the bits behind the round bit are zero. The bits of high are
        // tested first: they are rarely zero, so the branch is predictable.
        if ((m << shift) == high && low <= 1 && (m & 3) == 1
            && q >= format_t::tie_pow10_min && q <= format_t::tie_pow10_max)
        {
            m &= ~uint64_t{1};
        }
        m += (m & 1);
        m >>= 1;

        // 6. pack: the hidden bit of m adds 1 to the exponent, so does the
        // carry of rounding.
        const uint64_t bits =
            (static_cast<uint64_t>(e - 1) << format_t::mantissa_bits) + m;
        return (bits >= infinity) ? infinity : static_cast<uint_t>(bits);
    }

    // Slow path: compare the decimal with the halfway of float "lo" and its
    // next float, return -1 (decimal < halfway), 0 (equal), 1 (greater).
    // The decimal and the halfway are scaled to big integers, the compare is
    // exact.
    static inline int compare_halfway(
        const char* int_begin, const char* int_end,
        const char* frac_begin, const char* frac_end, int64_t q, uint_t lo)
    {
        // decimal = d * 10^q. A halfway has 767 significant digits at most,
        // so the digits behind "digits_max" are cut: they only tell whether
        // the decimal is greater than the digits that are kept.
        const uint32_t digits_max = 800;
        bigint d(0);
        uint32_t count = 0;
        bool greater = false;
        const char* c = int_begin;
        const char* e = int_end;
        for (int part = 0; part < 2; ++part, c = frac_begin, e = frac_end)
        {
            for (; c < e; ++c)
            {
                const uint32_t digit = static_cast<uint32_t>(*c - '0');
                if (count < digits_max)
                {
                    d.mul_add(10, digit);
                    count += (count != 0 || digit != 0);
                }
                else
                {
                    greater = greater || (digit != 0);
                    ++q;
                }
            }
        }
        if (greater)
        {
            d.mul_add(10, 1);
            --q;
        }

        // lo = m * 2^(p + 1), halfway = (2 * m + 1) * 2^p.
        const uint_t hidden = uint_t{1} << format_t::mantissa_bits;
        uint64_t m = lo & (hidden - 1);
        int32_t p = static_cast<int32_t>(lo >> format_t::mantissa_bits);
        if (p == 0)
        {
            p = 1;          // subnormal
        }
        else
        {
            m |= hidden;
        }
        p += format_t::exponent_min - format_t::mantissa_bits - 1;
        bigint h(m * 2 + 1);

        // d * 10^q <=> h * 2^p: move the negative powers to the other side.
        if (q >= 0)
        {
            d.mul_pow5(static_cast<uint32_t>(q));
        }
        else
        {
            h.mul_pow5(static_cast<uint32_t>(-q));
        }
        if (p >= q)
        {
            h.mul_pow2(static_cast<uint32_t>(p - q));
        }
        else
        {
            d.mul_pow2(static_cast<uint32_t>(q - p));
        }
        return bigint::compare(d, h);
    }
};


////////////////////////////////////////////////////////////////////////////////
} // namespace lemire_detail
} // namespace eco
