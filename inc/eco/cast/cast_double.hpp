#pragma once
/*******************************************************************************
@ name

@ function

@ exception

@ note

--------------------------------------------------------------------------------
@ [2024-09-04] ujoy created


--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/prec.hpp>
#include <eco/type/number.hpp>
#include <eco/cast/cast_integer.hpp>
#include <eco/cast/cast_double_ryu.hpp>
#include <eco/cast/cast_double_lemire.hpp>
#include <cstring>
#include <limits>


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
// Cast a float/double to text, based on the Ryu shortest round-trip decimal.
//   float  -> f2d
//   double -> d2d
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
    inline double_to_string& cast(float_t v)
    {
        const ryu_detail::decimal d = to_decimal(v);

        // The text is written from back to front: [sign]number[%].
        // The buffer is filled with '0' first, so that pushing zeros only
        // needs to move the write position.
        m_result.reset();
        memset(&m_result.buff[result_t::capacity - 1 - text_max], '0', text_max);
        if (m_format.percent)
        {
            m_result.push_front('%');
        }

        if (d.kind == ryu_detail::decimal_kind::nan)
        {
            m_result.push_front("NaN", 3);
            return *this;
        }
        if (d.kind == ryu_detail::decimal_kind::infinity)
        {
            m_result.push_front("Infinity", 8);
        }
        else
        {
            write(d);
        }

        if (d.negative)
        {
            m_result.push_front('-');
        }
        else if (m_format.positive)
        {
            m_result.push_front('+');
        }
        return *this;
    }

    inline const char* c_str() const { return m_result.c_str(); }
    inline uint32_t    size () const { return m_result.size();  }

private:
    typedef eco::cast_detail::result result_t;

    // Buffer: fail flag + leading zeros of push_digits (at most 8) + text (at
    // most 26: "-1.23456789012345678E-308%") + '\0'.
    static const uint32_t text_max = 8 + 26;
    static_assert(result_t::capacity >= 1 + text_max + 1,
        "result buffer is too small");

    // Decimal number: m * 10^e, m has n digits.
    struct number
    {
        uint64_t m;
        int32_t  e;
        int32_t  n;
    };

    static inline ryu_detail::decimal to_decimal(float v)
    {
        return ryu_detail::float_to_decimal::cast(v);
    }
    static inline ryu_detail::decimal to_decimal(double v)
    {
        return ryu_detail::double_to_decimal::cast(v);
    }

    // Write a finite number in the format mode.
    inline void write(const ryu_detail::decimal& d)
    {
        // value = m * 10^e; percent scales it by 100, zero has no scale.
        number sci;
        sci.m = d.mantissa;
        sci.e = d.exponent + ((m_format.percent && d.mantissa != 0) ? 2 : 0);
        sci.n = static_cast<int32_t>(eco::decimal_digits(d.mantissa));

        bool   fixed = false;
        number fix = sci;
        if (m_format.mode != double_format::mode_e)
        {
            round_f(fix);
            // mode_f: fixedpoint if the whole text is not too long.
            // mode_g: fixedpoint if it is not longer than scientific.
            int32_t limit = double_format::fixed_size_max - m_result.size()
                - (d.negative || m_format.positive);
            if (m_format.mode == double_format::mode_g)
            {
                round_e(sci);
                limit = size_e(sci);
            }
            fixed = (size_f(fix) <= limit);
        }

        if (fixed)
        {
            write_f(fix);
        }
        else
        {
            round_e(sci);
            write_e(sci);
        }
    }

private:
    // Remove the lowest `drop` (> 0) digits of x and round the last digit.
    inline void round(number& x, int32_t drop) const
    {
        uint64_t q = 0;
        if (drop <= x.n)    // or else x is too small and rounds to zero
        {
            const uint64_t p = eco::pow10ll(static_cast<uint32_t>(drop));
            q = x.m / p;
            const uint64_t r = x.m - q * p;
            // r > half: round up; r = half: round up or to the even digit.
            const uint64_t tie =
                (m_format.rounding == double_format::round_half_up)
                ? 1 : (q & 1);
            q += (r + tie > p / 2);
        }
        x.m = q;
        x.e += drop;
        x.n = static_cast<int32_t>(eco::decimal_digits(q));
    }

    // Scientific: keep `prec` digits after the decimal point.
    inline void round_e(number& x) const
    {
        const int32_t keep = m_format.prec + 1;
        if (m_format.prec < 0 || x.n <= keep)
        {
            return;
        }
        round(x, x.n - keep);
        if (x.n > keep)     // 9.99 -> 10.0 -> 1.00E1
        {
            x.m /= 10;
            x.e += 1;
            x.n -= 1;
        }
    }

    // Fixedpoint: keep `prec` digits after the decimal point.
    inline void round_f(number& x) const
    {
        const int32_t drop = -x.e - m_format.prec;
        if (m_format.prec < 0 || drop <= 0)
        {
            return;
        }
        round(x, drop);
    }

private:
    // Scientific exponent of x: d.ddd * 10^exp.
    static inline int32_t exp_e(const number& x)
    {
        return x.e + x.n - 1;
    }

    // Digits after the decimal point.
    inline int32_t frac_e(const number& x) const
    {
        return (m_format.prec < 0) ? (x.n - 1) : m_format.prec;
    }
    inline int32_t frac_f(const number& x) const
    {
        if (m_format.prec >= 0)
        {
            return m_format.prec;
        }
        return (x.e < 0) ? -x.e : 0;
    }

    // Text size of the number, sign and '%' are not included.
    inline int32_t size_e(const number& x) const
    {
        const int32_t exp = exp_e(x);
        const int32_t frac = frac_e(x);
        return 1 + (frac > 0) + frac + 1 + (exp < 0) + static_cast<int32_t>(
            eco::decimal_digits(static_cast<uint32_t>(exp < 0 ? -exp : exp)));
    }
    inline int32_t size_f(const number& x) const
    {
        const int32_t frac = frac_f(x);
        const int32_t integer = x.n + x.e;
        return (integer > 0 ? integer : 1) + (frac > 0) + frac;
    }

private:
    inline void push_zeros(int32_t n)
    {
        m_result.pos -= static_cast<uint32_t>(n);
    }

    // Push the n digits of v. To avoid branches on the digit count, v is
    // always written as 8 or 17 digits: the leading zeros in front of the n
    // digits are dropped by setting the position.
    inline void push_digits(uint64_t v, int32_t n)
    {
        typedef eco::integer_to_string_decimal dec;
        char* const end = &m_result.buff[m_result.pos];
        if (v < 100000000)
        {
            dec::put_8(end - 8, static_cast<uint32_t>(v));
        }
        else
        {
            const uint64_t h = v / 100000000;
            const uint32_t t = static_cast<uint32_t>(h / 100000000);
            dec::put_8(end - 8, static_cast<uint32_t>(v - h * 100000000));
            dec::put_8(end - 16, static_cast<uint32_t>(h - uint64_t{t} * 100000000));
            end[-17] = static_cast<char>('0' + t);
        }
        m_result.pos -= static_cast<uint32_t>(n);
    }

    // Scientific: d[.ddd]E[-]exp
    inline void write_e(const number& x)
    {
        const int32_t  exp = exp_e(x);
        const uint32_t abs = static_cast<uint32_t>(exp < 0 ? -exp : exp);
        // The exponent is always written as 4 digits and '-', the size of
        // the exponent and its sign decide how many chars are kept: no branch.
        const uint32_t pos = m_result.pos - (1 + (abs >= 10) + (abs >= 100));
        eco::integer_to_string_decimal::put_4(
            &m_result.buff[m_result.pos - 4], abs);
        m_result.buff[pos - 1] = '-';
        m_result.pos = pos - (exp < 0);
        m_result.push_front('E');

        const int32_t frac = frac_e(x);
        push_zeros(frac - (x.n - 1));
        push_digits(x.m, x.n);
        if (frac > 0)
        {
            m_result.edot();
        }
    }

    // Fixedpoint: ddd[.ddd]
    inline void write_f(const number& x)
    {
        const int32_t frac = frac_f(x);
        const int32_t integer = x.n + x.e;
        if (x.e >= 0)           // 12300[.00]
        {
            if (frac > 0)
            {
                push_zeros(frac);
                m_result.push_front('.');
            }
            push_zeros(x.e);
            push_digits(x.m, x.n);
        }
        else if (integer > 0)   // 12.3[00]
        {
            push_zeros(frac + x.e);
            push_digits(x.m, x.n);
            m_result.fdot(static_cast<uint32_t>(integer));
        }
        else                    // 0.00123[00]
        {
            push_zeros(frac + x.e);
            push_digits(x.m, x.n);
            push_zeros(-integer);
            m_result.push_front('.');
            m_result.push_front('0');
        }
    }

private:
    eco::double_format          m_format;
    eco::cast_detail::result    m_result;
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
