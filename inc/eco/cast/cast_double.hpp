#pragma once
/*******************************************************************************
@ name
    cast_double.hpp

@ function
    eco::double_to_string: float/double to text.
    eco::string_to_double: text to float/double.

@ note
    The shortest decimal of a number is computed by one of two kernels:
    1. cast_double_zmij.hpp: Zmij, it is the default one and the faster one.
    2. cast_double_ryu.hpp : Ryu, if the macro "eco_ryu" is defined. Define it
       for the whole project (not in a source file), or else the same class has
       two definitions (ODR).
    Both give the shortest decimal that is the nearest one to the number.

--------------------------------------------------------------------------------
@ [2024-09-04] ujoy created
@ [2026-12-25] ujoy add kernel Zmij, the text is written from front to back.

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/prec.hpp>
#include <eco/type/number.hpp>
#include <eco/cast/cast_integer.hpp>
#ifdef eco_ryu
#include <eco/cast/cast_double_ryu.hpp>
#else
#include <eco/cast/cast_double_zmij.hpp>
#endif
#include <eco/cast/cast_double_lemire.hpp>
#include <cstring>
#include <limits>
#include <type_traits>


eco_namespace(eco);
////////////////////////////////////////////////////////////////////////////////
class double_format
{
public:
    enum
    {
        mode_e = 1,        // scientific: for scientific notation.
        mode_f = 2,        // fixedpoint: for human reading.
        mode_g = 3,        // shortest:   for storage.
    };
    typedef int8_t mode_t;

    enum round_e
    {
        round_half_up   = 0,   // 0.5 -> 1, 1.5 -> 2, 2.5 -> 3
        round_half_even = 1,   // 0.5 -> 0, 1.5 -> 2, 2.5 -> 2 (banker)
    };

    // mode_f: a text longer than this is written in scientific instead,
    // because a very long fixedpoint number is hard to read.
    enum { fixed_size_max = 24 };

	/*
	fixedpoint: prec(-1): 1234.5
	fixedpoint, prec(0): 1235
	fixedpoint, prec(2): 1234.50
	fixedpoint, prec(2), percent(1): 123450.00%
	scientific: prec(-1): 1.2345E3
	scientific, prec(0): 1E3
	scientific, prec(2): 1.23E3
	scientific, prec(2), percent(1): 1.23E5%
	*/
	inline double_format(
        int8_t prec, mode_t mode, int8_t percent,
        int8_t positive = 0, int8_t rounding = round_half_up)
        : mode(mode)
        , prec(prec)
		, percent(percent)
		, positive(positive)
		, rounding(rounding)
    {}

public:
	int8_t mode     = mode_g;
    int8_t prec     = -1;
    int8_t percent  = false;
    int8_t positive = false;
    int8_t rounding = round_half_up;
};


////////////////////////////////////////////////////////////////////////////////
// The text of an exponent "[-]ddd" is looked up in one table (2.5 KB), e is in
// [-324, 315]: 5E-324 is the min double, and 1.8E310% is the max one.
//
// An entry is the 4 chars as a little endian integer. The 2 high bits of an
// ascii digit are 0, so that the highest bits of the entry are "size - 1".
template<typename T = void>
class exponent_text
{
public:
    // write 4 chars at p, return the end of the text.
    static eco_inline_force char* write(char* p, int32_t e)
    {
        const uint32_t v = DATA[e - min];
        const uint32_t text = v & 0x3FFFFFFF;
        memcpy(p, &text, 4);
        return p + 1 + (v >> 30);
    }

private:
    enum { min = -324, max = 315 };
    static const uint32_t DATA[max - min + 1];

    static constexpr uint32_t digit(int32_t v)
    {
        return static_cast<uint32_t>('0' + v % 10);
    }
    static constexpr uint32_t chars(int32_t e)
    {
        return (e < 0) ? '-' | (chars(-e) << 8)
            : (e < 10) ? digit(e)
            : (e < 100) ? digit(e / 10) | (digit(e) << 8)
            : digit(e / 100) | (digit(e / 10) << 8) | (digit(e) << 16);
    }
    static constexpr uint32_t size(int32_t e)
    {
        return (e < 0) ? 1 + size(-e) : 1 + (e >= 10) + (e >= 100);
    }
    static constexpr uint32_t entry(int32_t e)
    {
        return chars(e) | ((size(e) - 1) << 30);
    }
    static_assert(__BYTE_ORDER__ == __ORDER_LITTLE_ENDIAN__, "little endian");
};
#define eco_exponent_10(e) \
    entry(e),     entry(e + 1), entry(e + 2), entry(e + 3), entry(e + 4), \
    entry(e + 5), entry(e + 6), entry(e + 7), entry(e + 8), entry(e + 9)
#define eco_exponent_80(e) \
    eco_exponent_10(e),      eco_exponent_10(e + 10), \
    eco_exponent_10(e + 20), eco_exponent_10(e + 30), \
    eco_exponent_10(e + 40), eco_exponent_10(e + 50), \
    eco_exponent_10(e + 60), eco_exponent_10(e + 70)
template<typename T>
const uint32_t exponent_text<T>::DATA[max - min + 1] = {
    eco_exponent_80(-324), eco_exponent_80(-244),
    eco_exponent_80(-164), eco_exponent_80(-84),
    eco_exponent_80(-4),   eco_exponent_80(76),
    eco_exponent_80(156),  eco_exponent_80(236)
};
#undef eco_exponent_80
#undef eco_exponent_10


////////////////////////////////////////////////////////////////////////////////
// Cast a float/double to text, based on the shortest round-trip decimal.
//
// mode_e   : scientific, "1.2345E3".
// mode_f   : fixedpoint, "1234.5"; scientific if the text is longer than 24.
// mode_g   : the shorter one of fixedpoint and scientific.
// prec = -1: shortest round-trip digits.
// prec >= 0: exactly `prec` digits after the decimal point, limited to 17
//            (double) or 9 (float); missing digits are padded with '0', extra
//            digits are rounded half-up or half-even.
// percent  : multiply by 100 and append '%'.
// positive : write '+' for non-negative values (NaN never gets a sign).
template<typename float_t>
class double_to_string
{
public:
    // max decimal digits of float_t: double is 17, float is 9.
    enum { prec_max = std::numeric_limits<float_t>::max_digits10 };

    inline double_to_string(
        eco::double_format::mode_t mode = eco::double_format::mode_e,
        int8_t prec = -1,
        int8_t percent = 0,
        int8_t positive = 0,
        int8_t rounding = eco::double_format::round_half_up)
        : m_format(prec, mode, percent, positive, rounding)
    {
        m_format.prec = (prec > prec_max) ? int8_t(prec_max) : prec;
        m_text[slack] = '\0';
    }

    inline double_to_string& format(
        eco::double_format::mode_t mode,
        int8_t prec = -1,
        int8_t percent = 0,
        int8_t positive = 0,
        int8_t rounding = eco::double_format::round_half_up)
    {
        m_format.mode = mode;
        m_format.prec = (prec > prec_max) ? int8_t(prec_max) : prec;
        m_format.percent = percent;
        m_format.positive = positive;
        m_format.rounding = rounding;
        return *this;
    }

    // Cast a float/double to text using the configured format.
    // never inline: it is big, and the kernel needs all the registers, it is
    // slower if it is inlined into a loop.
    eco_inline_never double_to_string& cast(float_t value)
    {
        (m_format.prec < 0) ? do_cast<false>(value) : cast_prec(value);
        return *this;
    }

    inline const char* c_str() const { return &m_text[slack]; }
    inline uint32_t    size () const { return m_size; }

private:
    typedef eco::ieee_754_value<float_t> value_t;
#ifdef eco_ryu
    typedef typename std::conditional<sizeof(float_t) == 8,
        eco::ryu_detail::double_to_decimal,
        eco::ryu_detail::float_to_decimal>::type kernel_t;
#else
    typedef eco::zmij_detail::float_to_decimal<float_t> kernel_t;
#endif

    // The digits of a decimal number: a block of 16 digits and the last one.
    //     [lead zeros]d.ddd[zeros] * 10^e
    // The leading zeros aren't removed: the block is written `lead` chars ahead
    // of the text, and the text (or the slack) in front of it is overwritten.
    // So the kernel doesn't have to normalize the digits.
    struct digits
    {
        eco::decimal_digits_16 block;
        uint32_t last;
        int32_t lead;           // count of the leading zeros
        int32_t frac;           // count of the digits behind the first one
        int32_t e;

        // zero
        eco_inline_force digits()
            : block(0, 0), last(0), lead(0), frac(0), e(0)
        {}

        // (h * 10^9 + l * 10 + last) * 10^(e - 16): h, l in [0, 10^8), and it
        // isn't zero. Zero isn't checked here, because the compiler would
        // branch on "last", which is unpredictable.
        eco_inline_force digits(
            uint32_t h, uint32_t l, uint32_t last, int32_t e)
            : block(h, l), last(last)
        {
            const uint32_t mask = block.nonzero()
                | (static_cast<uint32_t>(last != 0) << 16);
            // the lowest bit is the first digit, the highest one is the last.
            this->lead = static_cast<int32_t>(eco::log2ll(mask & (0 - mask)));
            this->frac = static_cast<int32_t>(eco::log2ll(mask)) - this->lead;
            this->e = e - this->lead;
        }

        // store the last digit behind the block.
        eco_inline_force void store_last(char* p) const
        {
            *p = static_cast<char>('0' + last);
        }

        // m * 10^e: m has 17 digits at most.
        static eco_inline_force digits make(uint64_t m, int32_t e)
        {
            if (m < 100000000)
            {
                if (eco_unlikely(m == 0)) { return digits(); }
                return digits(static_cast<uint32_t>(m), 0, 0, e + 7);
            }
            const uint64_t q = m / 10;
            return make(q, static_cast<uint32_t>(m - q * 10), e);
        }
        // (q * 10 + last) * 10^e
        static eco_inline_force digits make(
            uint64_t q, uint32_t last, int32_t e)
        {
            const uint32_t h = static_cast<uint32_t>(q / 100000000);
            return digits(h,
                static_cast<uint32_t>(q - uint64_t{h} * 100000000), last,
                e + 16);
        }

        // m * 10^e without the last n digits, they are rounded.
        static eco_inline_force digits round(
            uint64_t m, int32_t e, int32_t n, int8_t rounding)
        {
            if (n <= 0)
            {
                return make(m, e);
            }
            // m < 10^17: it is rounded to zero if n > 17.
            const uint64_t p = eco::pow10ll(static_cast<uint32_t>(
                n < 18 ? n : 18));
            const uint64_t q = m / p;
            const uint64_t r = m - q * p;
            // r > half: round up; r = half: round up or to the even digit.
            const uint64_t tie =
                (rounding == double_format::round_half_up) ? 1 : (q & 1);
            return make(q + (r + tie > p / 2), e + n);
        }
    };

#ifdef eco_ryu
    // Get the shortest decimal of a finite number.
    static eco_inline_force eco::cast_detail::decimal shortest(
        float_t value, const value_t&)
    {
        return kernel_t::cast(value);
    }

    // Get the shortest digits of a finite number * 10^scale.
    static eco_inline_force digits split(
        float_t value, const value_t&, int32_t scale)
    {
        const eco::cast_detail::decimal d = kernel_t::cast(value);
        return digits::make(d.mantissa, d.exponent + scale);
    }
#else
    // an integer is very common, and it doesn't need the kernel (Ryu checks it
    // by itself).
    static eco_inline_force bool integer(const value_t& v, uint64_t& n)
    {
        return eco::cast_detail::small_integer<float_t>(
            v.f, static_cast<uint32_t>(v.e), n);
    }

    static eco_inline_force eco::cast_detail::decimal shortest(
        float_t value, const value_t& v)
    {
        uint64_t n = 0;
        return !integer(v, n) ? kernel_t::cast(value)
            : eco::cast_detail::decimal{
                n, 0, false, eco::cast_detail::decimal_kind::finite };
    }

    static eco_inline_force digits split(
        float_t, const value_t& v, int32_t scale)
    {
        uint64_t n = 0;
        if (integer(v, n) && n < 100000000)
        {
            return digits(static_cast<uint32_t>(n), 0, 0, 7 + scale);
        }
        if (eco_unlikely(v.zero()))
        {
            return digits();
        }
        // the kernel has already split the digits: 16 + 1 or 8 + 1.
        const typename kernel_t::result r = kernel_t::shortest(v);
        return (sizeof(float_t) == 8)
            ? digits::make(r.integer, r.digit, r.exponent + scale)
            : digits(static_cast<uint32_t>(r.integer), r.digit * 10000000, 0,
                r.exponent + 8 + scale);
    }
#endif

    // the shortest text doesn't need it, so it isn't a part of cast().
    eco_inline_never void cast_prec(float_t value)
    {
        do_cast<true>(value);
    }

    // The text is written from front to back: [sign]number[%].
    template<bool is_prec>
    eco_inline_force void do_cast(float_t value)
    {
        const value_t v(value);
        const bool negative = (v.s != 0);
        char* const begin = &m_text[slack];
        char* p = begin + (negative | (m_format.positive != 0));
        // the sign is always written, it is in front of the text if there is
        // none: no branch, because it may be unpredictable. '+' + 2 is '-'.
        const char sign = static_cast<char>('+' + 2 * negative);
        if (eco_unlikely(!v.finite()))
        {
            p[-1] = sign;
            p = write_special(begin, p, v.nan());
        }
        else
        {
            // the digits may be written over the sign.
            char* const number = p;
            const int32_t scale = (m_format.percent != 0) ? 2 : 0;
            p = is_prec ? write_prec(p, shortest(value, v), scale)
                : write(p, split(value, v, scale));
            number[-1] = sign;
        }
        *p = '%';
        p += (m_format.percent != 0);
        *p = '\0';
        m_size = static_cast<uint32_t>(p - begin);
    }

    static inline char* write_special(char* begin, char* p, bool nan)
    {
        if (nan)                // no sign
        {
            memcpy(begin, "NaN", 3);
            return begin + 3;
        }
        memcpy(p, "Infinity", 8);
        return p + 8;
    }

    // Write all the digits of a finite number, return the end of the text.
    eco_inline_force char* write(char* p, const digits& d) const
    {
        if (m_format.mode != double_format::mode_e)
        {
            if (static_cast<uint32_t>(d.e) < static_cast<uint32_t>(d.frac))
            {
                // 12.3: it is always shorter than scientific, and the point is
                // always in the block.
                return write_point(p, d, d.frac);
            }
            if (fixed(p, d))
            {
                return (d.e < 0)
                    ? write_small(p, d, d.frac - d.e) : write_integer(p, d);
            }
        }
        return write_e(p, d, d.frac);
    }

    // Is the number (e < 0 or an integer) written in fixedpoint?
    // mode_f: if the whole text is not too long.
    // mode_g: if it is not longer than scientific, that is size_f <= size_e:
    //     0.0012: 2 + frac - e <= 1 + (frac > 0) + frac + 3 + (e <= -10)
    //     1200  : 1 + e        <= 1 + (frac > 0) + frac + 2 + (e >= 10)
    eco_inline_force bool fixed(const char* p, const digits& d) const
    {
        if (m_format.mode != double_format::mode_g)
        {
            return (d.e < 0 ? 2 + d.frac - d.e : 1 + d.e) <= fixed_max(p);
        }
        // most of the random numbers are out of range: only one branch.
        const int32_t point = (d.frac > 0);
        return static_cast<uint32_t>(d.e + 3) <= 23 && ((d.e < 0)
            ? -d.e <= 2 + point
            : d.e <= 2 + point + d.frac + (d.e >= 10));
    }
    // the max size of a fixedpoint number without the sign and '%'.
    inline int32_t fixed_max(const char* p) const
    {
        return double_format::fixed_size_max - (m_format.percent != 0)
            - static_cast<int32_t>(p - c_str());
    }

private:
    // Scientific: d[.ddd]E[-]exp
    static eco_inline_force char* write_e(
        char* p, const digits& d, int32_t frac)
    {
        char* const q = p + 1 - d.lead;
        d.block.store(q);
        d.store_last(q + 16);
        p[0] = p[1];
        p[1] = '.';
        p += 1 + (frac > 0) + frac;
        p[0] = 'E';
        return exponent_text<>::write(p + 1, d.e);
    }

    // Fixedpoint: 0.00ddd, frac: count of the digits behind the point.
    static eco_inline_force char* write_small(
        char* p, const digits& d, int32_t frac)
    {
        memset(p, '0', fixed_size);
        char* const q = p + 1 - d.e - d.lead;
        d.block.store(q);
        d.store_last(q + 16);
        p[1] = '.';
        return p + 2 + frac;
    }

    // Fixedpoint: ddd000
    static eco_inline_force char* write_integer(char* p, const digits& d)
    {
        memset(p, '0', fixed_size);
        char* const q = p - d.lead;
        d.block.store(q);
        d.store_last(q + 16);
        return p + 1 + d.e;
    }

    // Fixedpoint: dd.ddd, frac: count of the digits behind the first one.
    // The point must be in the block or next to it: e + lead < 16.
    static eco_inline_force char* write_point(
        char* p, const digits& d, int32_t frac)
    {
        char* const q = p - d.lead;
        d.block.store_split(q, static_cast<uint32_t>(d.e + 1 + d.lead));
        d.store_last(q + 17);
        p[1 + d.e] = '.';
        return p + 2 + frac;
    }

private:
    // Write a finite number * 10^scale with `prec` digits after the decimal
    // point: the number is rounded before its digits are computed.
    eco_inline_force char* write_prec(
        char* p, const eco::cast_detail::decimal& d, int32_t scale) const
    {
        const int32_t prec = m_format.prec;
        const int32_t e = d.exponent + scale;
        // e >= 24: it has more than 24 digits, that is always too long.
        if (m_format.mode != double_format::mode_e
            && e < double_format::fixed_size_max)
        {
            const digits f = digits::round(
                d.mantissa, e, -e - prec, m_format.rounding);
            const int32_t size = (f.e > 0 ? f.e : 0) + 1 + (prec > 0) + prec;
            if (size <= (m_format.mode == double_format::mode_f
                ? fixed_max(p) : size_e(round_e(d, e).e, prec)))
            {
                return write_fixed(p, f, prec);
            }
        }
        memset(p, '0', fixed_size);
        return write_e(p, round_e(d, e), prec);
    }

    // round to 1 + prec digits.
    eco_inline_force digits round_e(
        const eco::cast_detail::decimal& d, int32_t e) const
    {
        const int32_t size =
            static_cast<int32_t>(eco::decimal_digits(d.mantissa));
        return digits::round(d.mantissa, e, size - 1 - m_format.prec,
            m_format.rounding);
    }
    // the text size of a scientific number without the sign and '%'.
    static inline int32_t size_e(int32_t e, int32_t frac)
    {
        const int32_t abs = (e < 0) ? -e : e;
        return 1 + (frac > 0) + frac
            + 1 + (e < 0) + 1 + (abs >= 10) + (abs >= 100);
    }

    // Fixedpoint with `prec` digits after the decimal point.
    static eco_inline_force char* write_fixed(
        char* p, const digits& d, int32_t prec)
    {
        if (d.e < 0)            // 0.0012[00]
        {
            return write_small(p, d, prec);
        }
        char* const end = p + 1 + d.e + (prec > 0) + prec;
        if (d.e + d.lead < 16)  // 12.3[00]
        {
            memset(p, '0', fixed_size);
            write_point(p, d, 0);
        }
        else                    // 12300[.00]
        {
            write_integer(p, d);
            p[1 + d.e] = '.';
        }
        return end;
    }

private:
    // The longest text has 26 chars: "-1.23456789012345678E-308%", and the
    // longest fixedpoint one has 25. But the digits are written as a block of
    // 17 chars: it begins `lead` (<= 16) chars in front of the text, and it
    // ends at 1 + 24 + 17 in "0.000[digits]".
    enum { slack = 16, fixed_size = 32, capacity = slack + 48 };
    static_assert(int(double_format::fixed_size_max) <= 24, "text is too long");

    eco::double_format  m_format;
    uint32_t            m_size = 0;
    char                m_text[capacity];   // [slack]text
};


////////////////////////////////////////////////////////////////////////////////
// Cast text to float/double: the result is the nearest float of the decimal
// number (correctly rounded), based on the Eisel-Lemire algorithm.
//
// text   : [space][+|-]number[%]
// number : digits[.digits][exp] | .digits[exp] | inf | infinity | nan
// exp    : (e|E)[+|-]digits
// percent: "12.5%" is 0.125, so that the text of double_to_string is cast back.
//
// error  :  0: success.
//          -1: the text is empty.
//          -4: invalid char, "end" points to it, and "value" is the number in
//              front of it: "1.5kg" -> 1.5.
//          -5: the number is too large, "value" is +/-infinity.
// A number that is too small is rounded to zero, it isn't an error.
template<typename float_t>
class string_to_double
{
public:
    // The parser is inlined into the caller on purpose (like fast_float), only
    // the rare cases (more than 19 digits, inf/nan) are function calls.
    eco_inline_force string_to_double(const eco::string_view& v)
    {
        this->error = do_cast(v);
    }

    eco_inline_force eco::bool_t cast(const eco::string_view& v)
    {
        this->value = 0;
        this->end   = NULL;
        this->error = do_cast(v);
        return this->error == 0;
    }

    inline const char* error_message() const
    {
        switch (this->error)
        {
        case -1: return "string number is empty";
        case -4: return "string has invalid number char";
        case -5: return "string number is too large";
        }
        return "";
    }

    // cast result
    float_t     value = 0;
    int         error = 0;
    const char* end = NULL;

private:
    typedef eco::lemire_detail::decimal_to_double<float_t> decimal_t;

    eco_inline_force int do_cast(const eco::string_view& v)
    {
        using namespace eco::cast_detail;

        // skip whitespace/tab/enter char or v.c_str() is null
        const char* c = v.c_str();
        const char* const e = v.c_end();
        for (; c < e && eco::empty(*c); ++c) {}
        if (c >= e) { return -1; }

        // sign: a predictable branch is faster than "c += sign" here, the
        // loads of the digits don't have to wait for the first char.
        const bool negative = (*c == '-');
        if (negative || *c == '+') { ++c; }

        // digits[.digits]: all the digits are accumulated into w, it wraps
        // if there are more than 19 digits, then it is parsed again later.
        // The integer part is usually short and the fraction is long.
        uint64_t w = 0;
        const char* const int_begin = c;
        c = parse_digits_1(c, e, w);
        const char* const int_end = c;
        const char* frac_begin = c;
        if (c < e && *c == '.')
        {
            frac_begin = ++c;
            c = parse_digits_8(c, e, w);
            c = parse_digits_4(c, e, w);
            c = parse_digits_1(c, e, w);
        }
        const char* const frac_end = c;
        const int64_t count = (int_end - int_begin) + (frac_end - frac_begin);
        if (eco_unlikely(count == 0))
        {
            return do_special(int_begin, e, negative);
        }

        // number = w * 10^q
        int64_t q = frac_begin - frac_end;
        if (c < e)
        {
            c = suffix(c, e, q);
        }
        const float_t x = eco_likely(count <= 19)
            ? decimal_t::cast(w, q)
            : decimal_t::cast(int_begin, int_end, frac_begin, frac_end, q);
        return finish(x, negative, c, e);
    }

    // [exp][%]: add the exponent to q, return the end of the number.
    static inline const char* suffix(const char* c, const char* e, int64_t& q)
    {
        if ((*c | 0x20) == 'e')
        {
            const char* p = c + 1;
            const bool negative = (p < e && *p == '-');
            p += (negative || (p < e && *p == '+'));
            // 'e' without digits isn't a part of the number.
            if (p < e && digit(*p))
            {
                // the exponent is limited: it is already larger than the
                // size of any text, the number is zero or infinity.
                int64_t x = 0;
                for (; p < e && digit(*p); ++p)
                {
                    if (x < (int64_t{1} << 40)) { x = x * 10 + (*p - '0'); }
                }
                q += negative ? -x : x;
                c = p;
            }
        }
        if (c < e && *c == '%')
        {
            q -= 2;
            ++c;
        }
        return c;
    }

    static inline bool digit(char c)
    {
        return static_cast<uint8_t>(c - '0') <= 9;
    }

    // set the result of number x, the text of the number ends at c.
    inline int finish(float_t x, bool negative, const char* c, const char* e)
    {
        this->value = negative ? -x : x;
        if (eco_unlikely(x > (std::numeric_limits<float_t>::max)()))
        {
            return -5;
        }
        if (eco_unlikely(c < e))
        {
            this->end = c;
            return -4;
        }
        return 0;
    }

    // the number has no digit: "inf", "infinity", "nan" (case insensitive).
    eco_inline_never int do_special(const char* c, const char* e, bool negative)
    {
        const size_t size = static_cast<size_t>(e - c);
        float_t x = 0;
        if (size >= 3 && eco::iequal(c, "nan", 3))
        {
            c += 3;
            x = std::numeric_limits<float_t>::quiet_NaN();
        }
        else if (size >= 3 && eco::iequal(c, "inf", 3))
        {
            c += (size >= 8 && eco::iequal(c, "infinity", 8)) ? 8 : 3;
            x = std::numeric_limits<float_t>::infinity();
        }
        else if (size == 0)
        {
            return -1;      // sign only
        }
        else
        {
            this->end = c;
            return -4;
        }
        c += (c < e && *c == '%');
        this->value = negative ? -x : x;
        if (c < e)
        {
            this->end = c;
            return -4;
        }
        return 0;
    }
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco);
