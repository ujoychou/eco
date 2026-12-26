#pragma once
/*******************************************************************************
@ name
    cast_double_exact.hpp

@ function
    double -> decimal digits of a given precision, it is the kernel of "%.2f",
    "%e" and "%g".

@ reference
    https://github.com/vitaut/zmij (write_fixed, to_decimal_big), it is also the
    kernel of https://github.com/fmtlib/fmt.

@ note
    The exact binary value is rounded (half to even), as C requires:
        2.675 is 2.67499999999999982236431605997495353221893310546875
        "%.2f" -> "2.67"
    It isn't the same as eco::double_to_string with a precision, that one rounds
    the shortest decimal: 2.675 -> "2.68".

    1. up to 18 digits: 128 bit integers and the table that is shared by all the
       kernels (cast_decimal.hpp), no more table.
    2. more digits, or a number that is out of the table: big integer, all the
       memory is on the stack.

@ license
    Derived from https://github.com/vitaut/zmij, Copyright (c) 2025 Victor
    Zverovich, used under the MIT License, see LICENSE-THIRD-PARTY.

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/prec.hpp>
#include <eco/type/number.hpp>
#include <eco/cast/cast_decimal.hpp>
#include <eco/cast/cast_integer.hpp>


eco_namespace(eco);
eco_namespace(cast_detail);
////////////////////////////////////////////////////////////////////////////////
// A big unsigned integer: base 2^32, little endian. It is just large enough for
// f * 5^1074 and f * 2^971, f < 2^53.
class exact_bigint
{
public:
    // 53 bits + 1074 * log2(5) bits = 2547 bits.
    enum { capacity = 80 };

    explicit inline exact_bigint(uint64_t v) : m_size(2)
    {
        m_limb[0] = static_cast<uint32_t>(v);
        m_limb[1] = static_cast<uint32_t>(v >> 32);
        trim();
    }

    inline bool zero() const { return m_size == 0; }

    // this *= v, v isn't 0.
    inline void multiply(uint32_t v)
    {
        uint64_t carry = 0;
        for (uint32_t i = 0; i < m_size; ++i)
        {
            carry += static_cast<uint64_t>(m_limb[i]) * v;
            m_limb[i] = static_cast<uint32_t>(carry);
            carry >>= 32;
        }
        if (carry != 0) { m_limb[m_size++] = static_cast<uint32_t>(carry); }
    }

    // this *= 5^n
    inline void multiply_pow5(uint32_t n)
    {
        // 5^13 is the largest one in 32 bits.
        for (; n >= 13; n -= 13) { multiply(1220703125u); }
        uint32_t v = 1;
        for (; n > 0; --n) { v *= 5; }
        multiply(v);
    }

    // this *= 2^n
    inline void shift_left(uint32_t n)
    {
        multiply(1u << (n & 31));
        const uint32_t limbs = n >> 5;
        if (limbs == 0 || m_size == 0) { return; }
        memmove(&m_limb[limbs], &m_limb[0], m_size * sizeof(m_limb[0]));
        memset(&m_limb[0], 0, limbs * sizeof(m_limb[0]));
        m_size += limbs;
    }

    // this /= 10^9, return the remainder.
    inline uint32_t divide_1e9()
    {
        uint64_t r = 0;
        for (uint32_t i = m_size; i > 0; --i)
        {
            r = (r << 32) | m_limb[i - 1];
            m_limb[i - 1] = static_cast<uint32_t>(r / 1000000000u);
            r %= 1000000000u;
        }
        trim();
        return static_cast<uint32_t>(r);
    }

private:
    inline void trim()
    {
        while (m_size > 0 && m_limb[m_size - 1] == 0) { --m_size; }
    }

    uint32_t m_size;
    uint32_t m_limb[capacity];
};


////////////////////////////////////////////////////////////////////////////////
// number = d.ddd * 10^e, the digits are in the buffer of the caller.
struct exact_digits
{
    const char* text;
    int32_t     size;   // it is at least 1, zero is "0"
    int32_t     e;      // the exponent of the first digit
};

class double_to_exact
{
    typedef eco::ieee_754<double> ieee_754_t;
    typedef eco::ieee_754_value<double> value_t;

public:
    // a double has 767 significant digits at most, and 9 digits are written at
    // once.
    enum { capacity = 784 };

    // Round a finite number to `count` significant digits (count > 0), the sign
    // is ignored. The missing digits are 0: 0.5 is "5" even if count is 3.
    static inline exact_digits significant(
        double v, int32_t count, char (&buff)[capacity])
    {
        return cast(value_t(v), count, false, buff);
    }

    // Round a finite number to `prec` digits behind the decimal point.
    static inline exact_digits fixed(
        double v, int32_t prec, char (&buff)[capacity])
    {
        return cast(value_t(v), prec, true, buff);
    }

private:
    static inline exact_digits zero()
    {
        return exact_digits{ "0", 1, 0 };
    }
    // 10^-prec
    static inline exact_digits one(int32_t prec)
    {
        return exact_digits{ "1", 1, -prec };
    }

    // floor(log10(2^e)), e in [-1334, 2620].
    static inline int32_t log10_pow2(int32_t e)
    {
        return (e * 315653) >> 20;
    }
    // floor(log2(10^e)), e in [-350, 350].
    static inline int32_t log2_pow10(int32_t e)
    {
        return (e * 217707) >> 16;
    }

    static inline exact_digits cast(
        const value_t& v, int32_t prec, bool is_fixed, char* buff)
    {
        if (v.zero()) { return zero(); }

        // v = f * 2^e, the highest bit of f is the bit 52.
        uint64_t f = v.f;
        int32_t e = 1 - ieee_754_t::bias_all;
        if (v.e != 0)
        {
            f |= ieee_754_t::hide_f;
            e = v.e - ieee_754_t::bias_all;
        }
        const int32_t zeros = static_cast<int32_t>(eco::clzll(f)) - 11;
        const uint64_t m = f << zeros;
        const int32_t me = e - zeros;

        // scaled = m * 2^me * 10^q: it has 18 or 19 digits.
        const int32_t q = 17 - log10_pow2(me + ieee_754_t::bits_f);
        if (eco_unlikely(q > pow5_table<>::max))
        {
            return cast_big(f, e, prec, is_fixed, buff);
        }
        // the high 128 bits of the 192 bit product. The table is rounded down,
        // "+ 1" makes it an upper bound.
        const uint64_t* const pow10 = pow5_table<>::get(q);
        const uint128 p = static_cast<uint128>(pow10[0]) * (m << 11)
            + mul_high(pow10[1] + 1, m << 11);
        const int32_t shift = 10 - me - log2_pow10(q);          // [1, 63]
        const uint64_t high = static_cast<uint64_t>(p >> 64);
        const uint64_t scaled = high >> shift;
        const uint64_t fraction = high << (64 - shift);
        const bool tail = static_cast<uint64_t>(p) != 0;

        const int32_t size = 18 + (scaled >= eco::pow10ll(18));
        int32_t lead = size - 1 - q;
        const int32_t count = is_fixed ? prec + lead + 1 : prec;
        if (eco_unlikely(count > 18))
        {
            return cast_big(f, e, prec, is_fixed, buff);
        }
        if (count <= 0)
        {
            // all the digits are dropped: it is 0 or 10^-prec.
            const uint64_t half = 5 * eco::pow10ll(17);
            const bool up = count == 0 && size == 18 && (scaled > half
                || (scaled == half && (fraction != 0 || tail)));
            return up ? one(prec) : zero();
        }

        uint64_t digits = scaled;
        bool up;
        if (count < size)
        {
            const uint64_t pow = eco::pow10ll(
                static_cast<uint32_t>(size - count));
            digits = scaled / pow;
            const uint64_t r = scaled - digits * pow;
            up = r > pow / 2 || (r == pow / 2
                && (fraction != 0 || tail || (digits & 1) != 0));
        }
        else
        {
            const uint64_t half = uint64_t{1} << 63;
            up = fraction > half || (fraction == half
                && (tail || (digits & 1) != 0));
        }
        digits += up;
        if (digits == eco::pow10ll(static_cast<uint32_t>(count)))
        {
            digits /= 10;       // 9.99 -> 10.0
            ++lead;
        }
        char* const end = buff + 24;
        const int32_t n = static_cast<int32_t>(
            integer_to_string_decimal::put(end, digits));
        return exact_digits{ end - n, n, lead };
    }

    // All the digits of f * 2^e are computed, and then they are rounded.
    static eco_inline_never exact_digits cast_big(
        uint64_t f, int32_t e, int32_t prec, bool is_fixed, char* buff)
    {
        // f * 2^-n = f * 5^n * 10^-n: it is an integer again.
        exact_bigint v(f);
        if (e >= 0) { v.shift_left(static_cast<uint32_t>(e)); }
        else { v.multiply_pow5(static_cast<uint32_t>(-e)); }

        char* const end = buff + capacity;
        char* p = end;
        while (!v.zero())
        {
            uint32_t r = v.divide_1e9();
            for (int32_t i = 0; i < 9; ++i, r /= 10)
            {
                *--p = static_cast<char>('0' + r % 10);
            }
        }
        while (*p == '0') { ++p; }

        int32_t size = static_cast<int32_t>(end - p);
        int32_t lead = size - 1 + (e < 0 ? e : 0);
        const int32_t count = is_fixed ? prec + lead + 1 : prec;
        if (count >= size)
        {
            return exact_digits{ p, size, lead };
        }
        if (count < 0)
        {
            return zero();
        }

        // half to even: "5000" is the half.
        bool up = p[count] > '5';
        if (p[count] == '5')
        {
            up = count > 0 && ((p[count - 1] - '0') & 1) != 0;
            for (int32_t i = count + 1; i < size && !up; ++i)
            {
                up = p[i] != '0';
            }
        }
        if (count == 0)
        {
            return up ? one(prec) : zero();
        }
        size = count;
        if (up)
        {
            // drop the trailing "9": 1.99 -> 2
            while (size > 0 && p[size - 1] == '9') { --size; }
            if (size == 0)
            {
                *p = '1';       // 9.99 -> 10
                return exact_digits{ p, 1, lead + 1 };
            }
            ++p[size - 1];
        }
        return exact_digits{ p, size, lead };
    }
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(cast_detail);
eco_namespace_end(eco);
