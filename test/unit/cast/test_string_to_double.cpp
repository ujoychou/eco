/*******************************************************************************
@ name
    test_string_to_double.cpp

@ function
    Test eco::string_to_double (eco/cast/cast_double.hpp) and its kernel
    (eco/cast/cast_double_lemire.hpp).
    example    : basic, rounding, error, special, percent, float.
    structured : table and kernel (the Eisel-Lemire kernel is migrated from
                 fast_float: every table entry and every power of ten is
                 compared with the vendored fast_float), halfway_short,
                 halfway_long (the decimals in the middle of two floats, and
                 their neighbours), prefix (every prefix of a text).
    oracle     : random (strtod/strtof of libc are correctly rounded, and
                 fast_float), round_trip (eco::double_to_string).
    exhaustive : DISABLED_float_exhaustive (all the values of float).
    All the random texts have no '\0' behind them.

@ note
    fast_float/fast_float.h is the single header of fastfloat/fast_float
    (https://github.com/fastfloat/fast_float, v8.4.0, commit 517e6b8, made by
    "script/amalgamate.py --license MIT", unmodified). It is only used by the
    tests, as the oracle of the kernel and a baseline of the performance.

--------------------------------------------------------------------------------
@ [2026-11-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/prec.hpp>
#include <eco/type/number.hpp>
#include <cfloat>
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <thread>

// the kernel "round" is private: open it for this file only. The headers
// that it includes are included above on purpose.
#define private public
#include <eco/cast/cast_double_lemire.hpp>
#undef private

#include <eco/cast/cast_double.hpp>
#include "cast_test.hpp"
#include "fast_float/fast_float.h"


////////////////////////////////////////////////////////////////////////////////
class string_to_double : public ::testing::Test
{
public:
    typedef cast_test::mismatch mismatch;

    template<typename float_t>
    static float_t to_float(const char* text)
    {
        eco::string_to_double<float_t> conv(text);
        EXPECT_EQ(conv.error, 0) << text;
        EXPECT_EQ(conv.end, nullptr) << text;
        return conv.value;
    }
    static double to_double(const char* text)
    {
        return to_float<double>(text);
    }
    static uint64_t bits_of(double v) { return cast_test::bits_of(v); }
    static uint32_t bits_of(float v)  { return cast_test::bits_of(v); }

    // libc: correctly rounded.
    static double libc(const char* text, char** end, double)
    {
        return strtod(text, end);
    }
    static float libc(const char* text, char** end, float)
    {
        return strtof(text, end);
    }

    // Check a text against libc. The text must be in the grammar that eco and
    // libc have in common: digits, '.', exponent, sign, spaces in front and
    // any invalid char (no "inf", "nan", "0x", '%').
    // value: the same bits. end: the same end of the number.
    // error: -1 if there is no number, -5 if libc gives infinity, -4 if the
    // number is in front of other chars.
    template<typename float_t>
    static void check(const std::string& text, mismatch& bad)
    {
        const cast_test::exact_text exact(text);
        const eco::string_to_double<float_t> a(exact.view());
        const long a_end = exact.offset(a.end);

        char* end = nullptr;
        const float_t want = libc(text.c_str(), &end, float_t());
        const long want_end = static_cast<long>(end - text.c_str());
        bool ok = true;
        if (a.error == -1)
        {
            ok = (want_end == 0);
        }
        else if (a.error == -4 && want_end == 0)
        {
            ok = (a.value == 0);    // no number at all
        }
        else
        {
            const bool whole = (want_end == static_cast<long>(text.size()));
            ok = (bits_of(a.value) == bits_of(want));
            if (std::isinf(want)) { ok = ok && (a.error == -5); }
            else if (whole)       { ok = ok && (a.error == 0 && a_end == -1); }
            else                  { ok = ok && (a.error == -4 && a_end == want_end); }
        }

        // the second oracle: fast_float.
        if (ok && a.error == 0)
        {
            const char* p = text.c_str();
            for (; *p == ' ' || *p == '\t' || *p == '\n' || *p == '\r'; ++p) {}
            float_t f = 0;
            const fast_float::from_chars_result res = fast_float::from_chars(
                p, text.c_str() + text.size(), f,
                fast_float::chars_format::general
                | fast_float::chars_format::allow_leading_plus);
            ok = (res.ptr == text.c_str() + text.size())
                && (bits_of(f) == bits_of(a.value));
        }
        if (!ok)
        {
            char line[256];
            snprintf(line, sizeof(line), "%s '%.80s%s' size=%zu: eco %.17g "
                "error %d end %ld, libc %.17g end %ld",
                sizeof(float_t) == 8 ? "double" : "float", text.c_str(),
                text.size() > 80 ? "..." : "", text.size(),
                static_cast<double>(a.value), a.error, a_end,
                static_cast<double>(want), want_end);
            bad.add() << line;
        }
    }

public:
    // a random float that is biased to the edges: subnormal, the smallest
    // and the largest exponents, around 1, powers of two.
    static double random_value(cast_test::random& rand, double)
    {
        uint64_t b = rand();
        const uint64_t keep = 0x800FFFFFFFFFFFFFull;
        switch (rand(8))
        {
        case 0: b &= keep; break;
        case 1: b = (b & keep) | ((1 + rand(3)) << 52); break;
        case 2: b = (b & keep) | ((0x7FE - rand(2)) << 52); break;
        case 3: b = (b & keep) | ((1023 - 60 + rand(140)) << 52); break;
        case 4: b = (b & ~keep) | (b & (uint64_t{1} << 63))
                    | (rand(2) != 0 ? 0 : 0xFFFFFFFFFFFFFull); break;
        }
        // not infinity or nan
        if (((b >> 52) & 0x7FF) == 0x7FF) { b &= ~(uint64_t{1} << 62); }
        return cast_test::double_of(b);
    }
    static float random_value(cast_test::random& rand, float)
    {
        uint32_t b = static_cast<uint32_t>(rand());
        const uint32_t keep = 0x807FFFFFu;
        switch (rand(6))
        {
        case 0: b &= keep; break;
        case 1: b = (b & keep) | static_cast<uint32_t>((1 + rand(3)) << 23); break;
        case 2: b = (b & keep) | static_cast<uint32_t>((0xFE - rand(2)) << 23); break;
        case 3: b = (b & ~keep) | (b & 0x80000000u)
                    | (rand(2) != 0 ? 0 : 0x7FFFFFu); break;
        }
        if (((b >> 23) & 0xFF) == 0xFF) { b &= ~(1u << 30); }
        return cast_test::float_of(b);
    }

    // The exact decimal "d.ddde[+-]xx" of the halfway between |x| and the
    // next float: it has up to 767 digits. The halfway of two doubles is
    // exact in long double (64 bits of mantissa), and printf is exact.
    static std::string halfway(double x)
    {
        char text[1400];
        const long double a = std::fabs(static_cast<long double>(x));
        long double b = std::nextafter(std::fabs(x), INFINITY);
        if (std::isinf(b)) { b = 0x1p1024L; }
        snprintf(text, sizeof(text), "%.1100Le", (a + b) / 2);
        return trim(text);
    }
    static std::string halfway(float x)
    {
        char text[512];
        const double a = std::fabs(static_cast<double>(x));
        double b = std::nextafter(std::fabs(x), std::numeric_limits<float>::infinity());
        if (std::isinf(b)) { b = 0x1p128; }
        snprintf(text, sizeof(text), "%.400e", (a + b) / 2);
        return trim(text);
    }

    // remove the zeros at the end of the mantissa: "1.2500e+01" -> "1.25e+01".
    static std::string trim(const std::string& text)
    {
        const size_t e = text.find('e');
        size_t z = e;
        for (; z > 0 && text[z - 1] == '0'; --z) {}
        if (text[z - 1] == '.') { --z; }
        return text.substr(0, z) + text.substr(e);
    }

    // Change the mantissa of "d.ddde[+-]xx" into a neighbour: one unit more
    // or less at the last digit, more digits behind it, or less digits.
    static std::string mutate(cast_test::random& rand, const std::string& text)
    {
        const size_t e = text.find('e');
        std::string m = text.substr(0, e);
        switch (rand(8))
        {
        case 0: break;
        case 1: m += "0000000000000000000000001"; break;
        case 2: m += "1"; break;
        case 3: m += std::string(rand(900), '0') + "1"; break;
        case 4:     // one unit less
        {
            for (size_t i = m.size(); i-- > 0; )
            {
                if (m[i] == '.') { continue; }
                if (m[i] > '0')  { --m[i]; break; }
                m[i] = '9';
            }
            if (rand(2) != 0) { m += "9999999999999999999999"; }
            break;
        }
        case 5: m += rand.digits(1 + rand(30)); break;
        case 6: if (m.size() > 3) { m.resize(2 + rand(m.size() - 2)); } break;
        default:    // another digit
        {
            const size_t i = 2 + rand(m.size() > 3 ? m.size() - 2 : 1);
            if (i < m.size() && m[i] != '.')
            {
                m[i] = static_cast<char>('0' + rand(10));
            }
            break;
        }
        }
        return m + text.substr(e);
    }

    // Write "d.ddde[+-]xx" in another form of the same number: no decimal
    // point, zeros in front or behind, fixedpoint, upper case 'E' ...
    static std::string reshape(cast_test::random& rand, const std::string& text)
    {
        const size_t e = text.find('e');
        if (e == std::string::npos) { return text; }
        const std::string m = text.substr(0, e);
        long x = atol(text.c_str() + e + 1);
        const size_t dot = m.find('.');
        std::string d = m;
        if (dot != std::string::npos)
        {
            d = m.substr(0, dot) + m.substr(dot + 1);
            x -= static_cast<long>(m.size() - dot - 1);
        }
        // number = d * 10^x
        const long size = static_cast<long>(d.size());
        switch (rand(6))
        {
        case 0:
            return d + "e" + std::to_string(x);
        case 1:
        {
            const long k = static_cast<long>(rand(30));
            return d + std::string(k, '0') + "E" + std::to_string(x - k);
        }
        case 2:
            return std::string(rand(30), '0') + d + "e" + (x >= 0 ? "+" : "")
                + std::to_string(x);
        case 3:
        {
            const long k = static_cast<long>(rand(40));
            return "0." + std::string(k, '0') + d + "e"
                + std::to_string(x + k + size);
        }
        case 4:     // fixedpoint
            if (x < 0 && -x < 400)
            {
                if (size > -x)
                {
                    return d.substr(0, size + x) + "." + d.substr(size + x);
                }
                return "0." + std::string(-x - size, '0') + d;
            }
            if (x >= 0 && x < 400)
            {
                return d + std::string(x, '0') + (rand(2) != 0 ? "" : ".0");
            }
            return text;
        }
        return text;
    }

    // one random text of the common grammar, see check().
    template<typename float_t>
    static std::string random_text(cast_test::random& rand)
    {
        const bool is_double = (sizeof(float_t) == 8);
        char buffer[1500];
        std::string text;
        const uint64_t kind = rand(10);
        if (kind < 3)           // a float that is printed with some digits
        {
            const float_t v = random_value(rand, float_t());
            const int digits = (rand(4) == 0) ? (is_double ? 16 : 8)
                : static_cast<int>(rand(is_double ? 40 : 25));
            snprintf(buffer, sizeof(buffer), "%.*e", digits,
                static_cast<double>(v));
            text = reshape(rand, buffer);
        }
        else if (kind < 5)      // the halfway of two floats and its neighbours
        {
            const float_t v = random_value(rand, float_t());
            text = reshape(rand, mutate(rand, halfway(v)));
            if (std::signbit(v)) { text = "-" + text; }
        }
        else if (kind < 8)      // random digits
        {
            const size_t n1 = (rand(4) == 0) ? 0 : rand(rand(8) == 0 ? 45 : 22);
            const size_t n2 = (rand(3) == 0) ? 0 : rand(rand(8) == 0 ? 45 : 22);
            text = rand.digits(n1);
            if (n2 > 0 || rand(4) == 0) { text += "." + rand.digits(n2); }
            if (rand(2) != 0)
            {
                long x = (rand(4) == 0) ? static_cast<long>(rand(700)) - 350
                    : static_cast<long>(rand(60)) - 30;
                if (!is_double && rand(2) != 0)
                {
                    x = static_cast<long>(rand(100)) - 50;
                }
                text += (rand(2) != 0) ? "e" : "E";
                if (x >= 0 && rand(4) == 0) { text += "+"; }
                text += std::to_string(x);
            }
        }
        else if (kind < 9)      // the edges of the range
        {
            static const char* edges[] = {
                "1.7976931348623157e308", "1.7976931348623158e308",
                "1.797693134862315807e308", "1.797693134862315808e308",
                "4.9406564584124654e-324", "2.4703282292062327e-324",
                "2.4703282292062328e-324", "2.2250738585072014e-308",
                "2.2250738585072011e-308", "3.4028234663852886e38",
                "3.4028235677973366e38", "3.4028235677973367e38",
                "1.401298464324817e-45", "7.006492321624085e-46",
                "7.006492321624086e-46", "1.1754943508222875e-38",
                "1.1754942106924411e-38", "9007199254740993e0",
                "9007199254740992e0", "16777217e0", "1e22", "1e23", "1e-22",
                "1e-23", "123456789012345678e0", "1234567890123456789e0",
                "12345678901234567890e0", "9999999999999999999e0",
                "18446744073709551615e0", "18446744073709551616e0" };
            text = reshape(rand, mutate(rand, edges[rand(30)]));
        }
        else                    // syntax noise
        {
            static const char chars[] = "0123456789..eE+-  \t";
            for (uint64_t n = rand(14); n > 0; --n) { text += chars[rand(19)]; }
            if (rand(3) == 0) { text = rand.digits(1 + rand(5)) + text; }
            if (rand(2) != 0)
            {
                // a char next to the digits (or a high byte) inside a run
                // of digits: the bit tricks must not take it as a digit.
                static const char noise[] = { '/', ':', ';', '@', 'a', '\x80',
                    '\xaf', '\xb9', '\xba', '\xc6', '\xff', '\x00', '\x10',
                    '\x2f', '\x3a' };
                text = rand.digits(rand(4)) + "." + rand.digits(1 + rand(24));
                text[rand(text.size())] = noise[rand(sizeof(noise))];
                if (rand(4) == 0)
                {
                    text[rand(text.size())] = noise[rand(sizeof(noise))];
                }
            }
        }
        if (rand(8) == 0)  { text = (rand(2) != 0 ? "-" : "+") + text; }
        if (rand(16) == 0) { text = (rand(2) != 0 ? " " : "\t \n") + text; }
        return text;
    }

public:
    // kernel: eco round(w, q) and fast_float compute_float(q, w) give the
    // same bits of float.
    template<typename float_t>
    static void check_kernel(uint64_t w, int64_t q, mismatch& bad)
    {
        typedef fast_float::binary_format<float_t> format_t;
        const fast_float::adjusted_mantissa am =
            fast_float::compute_float<format_t>(q, w);
        const uint64_t want = am.mantissa | (static_cast<uint64_t>(am.power2)
            << format_t::mantissa_explicit_bits());
        const uint64_t bits =
            eco::lemire_detail::decimal_to_double<float_t>::round(w, q);
        if (bits != want)
        {
            bad.add() << (sizeof(float_t) == 8 ? "double " : "float ") << w
                << "e" << q << std::hex << " eco=" << bits << " ref=" << want;
        }
    }

    // w * 10^q in 19 digits: cast(w, q) (Clinger's fast path or the kernel)
    // and the text "we[q]" give the float of libc.
    template<typename float_t>
    static void check_decimal(uint64_t w, int64_t q, mismatch& bad)
    {
        const std::string text = std::to_string(w) + "e" + std::to_string(q);
        const float_t want = libc(text.c_str(), nullptr, float_t());
        const float_t v =
            eco::lemire_detail::decimal_to_double<float_t>::cast(w, q);
        const eco::string_to_double<float_t> a(
            eco::string_view(text.c_str(), static_cast<uint32_t>(text.size())));
        if (bits_of(v) != bits_of(want) || bits_of(a.value) != bits_of(want)
            || a.error != (std::isinf(want) ? -5 : 0))
        {
            bad.add() << (sizeof(float_t) == 8 ? "double " : "float ") << text
                << std::hex << " kernel=" << bits_of(v) << " text="
                << bits_of(a.value) << " libc=" << bits_of(want);
        }
    }

    // the numbers w of the kernel tests: every count of bits and digits.
    static std::vector<uint64_t> kernel_numbers(cast_test::random& rand)
    {
        std::vector<uint64_t> list = { 0, 1, 2, 3, 5, 7, 9, UINT64_MAX,
            9999999999999999999ull, 1000000000000000000ull,
            9007199254740991ull, 9007199254740992ull, 9007199254740993ull,
            16777215, 16777216, 16777217 };
        for (int i = 0; i < 64; i += 3)
        {
            list.push_back(uint64_t{1} << i);
            list.push_back((uint64_t{1} << i) + 1);
            list.push_back((uint64_t{2} << i) - 1);
        }
        uint64_t pow10 = 1;
        for (int i = 0; i < 19; ++i, pow10 *= 10)
        {
            list.push_back(pow10 * (1 + rand(9)));
            list.push_back(pow10 * 10 - 1);
        }
        for (int i = 0; i < 24; ++i)
        {
            list.push_back(rand.bits());
            list.push_back(rand());
        }
        return list;
    }

    // The decimals w * 10^q (19 digits at most) that are exactly the halfway
    // of two floats, and their neighbours: the rounding to even of the
    // kernel. halfway = (2 * m + 1) * 2^j, m has `bits` + 1 bits.
    template<typename float_t>
    static void halfway_short(cast_test::random& rand, mismatch& bad)
    {
        typedef eco::lemire_detail::binary_format<float_t> format_t;
        const int bits = format_t::mantissa_bits;
        for (int q = format_t::tie_pow10_min - 1; q <= format_t::tie_pow10_max + 1; ++q)
        {
            for (int i = 0; i < 400; ++i)
            {
                unsigned __int128 w = (uint64_t{1} << (bits + 1)) + 1
                    + 2 * rand(uint64_t{1} << bits);
                for (int k = 0; k < (q < 0 ? -q : q); ++k)
                {
                    // q < 0: w = halfway * 5^-q. q > 0: halfway is the
                    // odd multiple of 5^q that is the nearest to w.
                    w = (q < 0) ? w * 5 : w / 5;
                }
                if (q > 0)
                {
                    w |= 1;
                    w <<= rand(8);
                }
                if (w >= (static_cast<unsigned __int128>(1) << 64) - 1 || w < 2)
                {
                    continue;
                }
                for (int d = -1; d <= 1; ++d)
                {
                    check_decimal<float_t>(static_cast<uint64_t>(w) + d, q, bad);
                    check_kernel<float_t>(static_cast<uint64_t>(w) + d, q, bad);
                }
            }
        }
    }

    // float -> text -> float: all the modes of double_to_string.
    template<typename float_t>
    static void round_trip(float_t v, mismatch& bad)
    {
        for (int mode = eco::double_format::mode_e;
            mode <= eco::double_format::mode_g; ++mode)
        {
            for (int flags = 0; flags < 4; ++flags)
            {
                const bool percent = (flags & 1) != 0;
                eco::double_to_string<float_t> conv(
                    static_cast<eco::double_format::mode_t>(mode), -1,
                    percent, (flags & 2) != 0);
                conv.cast(v);
                const cast_test::exact_text exact(
                    std::string(conv.c_str(), conv.size()));
                const eco::string_to_double<float_t> a(exact.view());

                // percent: the text is the decimal * 100, it is cast back to
                // the nearest float of decimal / 100, the decimal itself is
                // written by the scientific text.
                float_t want = v;
                if (percent && std::isfinite(v))
                {
                    std::string text = std::string(conv.c_str(), conv.size() - 1);
                    const size_t e = text.find('E');
                    const long x = (e == std::string::npos)
                        ? 0 : atol(text.c_str() + e + 1);
                    text = text.substr(0, e) + "e" + std::to_string(x - 2);
                    want = libc(text.c_str(), nullptr, float_t());
                }
                if (a.error != 0 || a.end != nullptr
                    || bits_of(a.value) != bits_of(want))
                {
                    bad.add() << "'" << conv.c_str() << "' -> "
                        << a.value << " error " << a.error;
                }
            }
        }
    }
};


////////////////////////////////////////////////////////////////////////////////
TEST_F(string_to_double, basic)
{
    EXPECT_EQ(to_double("0"), 0.0);
    EXPECT_EQ(bits_of(to_double("-0")), bits_of(-0.0));
    EXPECT_EQ(to_double("1"), 1.0);
    EXPECT_EQ(to_double("+1.5"), 1.5);
    EXPECT_EQ(to_double("-123.456"), -123.456);
    EXPECT_EQ(to_double("0.1"), 0.1);
    EXPECT_EQ(to_double("3.141592653589793"), 3.141592653589793);
    EXPECT_EQ(to_double("1."), 1.0);
    EXPECT_EQ(to_double(".5"), 0.5);
    EXPECT_EQ(to_double("-.5e1"), -5.0);
    EXPECT_EQ(to_double("1e3"), 1000.0);
    EXPECT_EQ(to_double("1E-3"), 0.001);
    EXPECT_EQ(to_double("1.5e+3"), 1500.0);
    EXPECT_EQ(to_double("0.000001234e6"), 1.234);
    EXPECT_EQ(to_double("1e0000000000000000000000002"), 100.0);
    EXPECT_EQ(to_double(" \t\n42"), 42.0);
    EXPECT_EQ(to_double("00012.50"), 12.5);
    EXPECT_EQ(to_double("12345678.12345678"), 12345678.12345678);
    EXPECT_EQ(to_double("9007199254740991"), 9007199254740991.0);

    // the text isn't null-terminated.
    const char* text = "123.456789";
    EXPECT_EQ(eco::string_to_double<double>(eco::string_view(text, 5)).value,
        123.4);
    EXPECT_EQ(eco::string_to_double<double>(eco::string_view(text, 4)).value,
        123.0);
}

// the result is correctly rounded: halfway is rounded to even.
TEST_F(string_to_double, rounding)
{
    // 2^53 + 1 is the halfway of 2^53 and 2^53 + 2.
    EXPECT_EQ(to_double("9007199254740993"), 9007199254740992.0);
    EXPECT_EQ(to_double("9007199254740995"), 9007199254740996.0);
    EXPECT_EQ(to_double("9007199254740993.000000000000000000000001"),
        9007199254740994.0);
    EXPECT_EQ(to_double("9007199254740992.999999999999999999999999"),
        9007199254740992.0);
    EXPECT_EQ(to_double("9007199254740993e0"), 9007199254740992.0);
    EXPECT_EQ(to_double("900719925474099.3e1"), 9007199254740992.0);

    // more than 19 digits.
    EXPECT_EQ(to_double(
        "0.1000000000000000055511151231257827021181583404541015625"), 0.1);
    EXPECT_EQ(to_double("12345678901234567890123456789"),
        12345678901234567890123456789.0);
    EXPECT_EQ(to_double("0.00000000000000000000000000000000012345"),
        1.2345e-34);
    // the halfway of 1 and 1 + 2^-52, and a digit behind it.
    EXPECT_EQ(to_double(
        "1.00000000000000011102230246251565404236316680908203125"), 1.0);
    EXPECT_EQ(to_double(
        "1.000000000000000111022302462515654042363166809082031250001"),
        1.0000000000000002);
    EXPECT_EQ(to_double(
        "1.00000000000000033306690738754696212708950042724609375"),
        1.0000000000000004);

    // edges.
    EXPECT_EQ(to_double("1.7976931348623157e308"),
        std::numeric_limits<double>::max());
    EXPECT_EQ(to_double("2.2250738585072014e-308"),
        std::numeric_limits<double>::min());
    EXPECT_EQ(bits_of(to_double("2.2250738585072011e-308")),
        0x000FFFFFFFFFFFFFull);
    EXPECT_EQ(to_double("4.9406564584124654e-324"),
        std::numeric_limits<double>::denorm_min());
    EXPECT_EQ(to_double("5e-324"),
        std::numeric_limits<double>::denorm_min());
    // half of the smallest subnormal: rounded to even (zero), or up.
    EXPECT_EQ(to_double("2.4703282292062327e-324"), 0.0);
    EXPECT_EQ(to_double("2.4703282292062328e-324"),
        std::numeric_limits<double>::denorm_min());
    // a number that is too small is zero, it isn't an error.
    EXPECT_EQ(to_double("1e-400"), 0.0);
    EXPECT_EQ(bits_of(to_double("-1e-400")), bits_of(-0.0));
    EXPECT_EQ(to_double("0e999999999999"), 0.0);
    EXPECT_EQ(to_double("1e-999999999999999999999"), 0.0);
}

TEST_F(string_to_double, error)
{
    typedef eco::string_to_double<double> conv_t;

    // empty
    EXPECT_EQ(conv_t("").error, -1);
    EXPECT_EQ(conv_t("   ").error, -1);
    EXPECT_EQ(conv_t("-").error, -1);
    EXPECT_EQ(conv_t(" +").error, -1);
    EXPECT_EQ(conv_t(eco::string_view("123", 0)).error, -1);
    EXPECT_STREQ(conv_t("").error_message(), "string number is empty");

    // invalid char: value is the number in front of it.
    const char* text = "1.5kg";
    conv_t a(text);
    EXPECT_EQ(a.error, -4);
    EXPECT_EQ(a.value, 1.5);
    EXPECT_EQ(a.end, text + 3);
    EXPECT_STREQ(a.error_message(), "string has invalid number char");

    text = "abc";
    EXPECT_FALSE(a.cast(text));
    EXPECT_EQ(a.error, -4);
    EXPECT_EQ(a.value, 0.0);
    EXPECT_EQ(a.end, text);

    // 'e' without digits isn't a part of the number.
    text = "1e+";
    EXPECT_FALSE(a.cast(text));
    EXPECT_EQ(a.error, -4);
    EXPECT_EQ(a.value, 1.0);
    EXPECT_EQ(a.end, text + 1);

    text = "1.2.3";
    EXPECT_FALSE(a.cast(text));
    EXPECT_EQ(a.value, 1.2);
    EXPECT_EQ(a.end, text + 3);

    text = "12 ";
    EXPECT_FALSE(a.cast(text));
    EXPECT_EQ(a.value, 12.0);
    EXPECT_EQ(a.end, text + 2);

    // a '.' without digits isn't a number.
    text = "-.";
    EXPECT_FALSE(a.cast(text));
    EXPECT_EQ(a.error, -4);
    EXPECT_EQ(a.end, text + 1);

    // the object is reused: the result is reset.
    EXPECT_TRUE(a.cast("2.5"));
    EXPECT_EQ(a.error, 0);
    EXPECT_EQ(a.value, 2.5);
    EXPECT_EQ(a.end, nullptr);
    EXPECT_STREQ(a.error_message(), "");

    // too large
    EXPECT_FALSE(a.cast("1e309"));
    EXPECT_EQ(a.error, -5);
    EXPECT_EQ(a.value, std::numeric_limits<double>::infinity());
    EXPECT_STREQ(a.error_message(), "string number is too large");
    EXPECT_FALSE(a.cast("-1.7976931348623159e308"));
    EXPECT_EQ(a.error, -5);
    EXPECT_EQ(a.value, -std::numeric_limits<double>::infinity());
    EXPECT_FALSE(a.cast("1e999999999999999999999"));
    EXPECT_EQ(a.error, -5);
    // the halfway of max and 2^1024 is rounded to infinity, below it is max.
    EXPECT_FALSE(a.cast("1.797693134862315808e308"));
    EXPECT_EQ(a.error, -5);
    EXPECT_TRUE(a.cast("1.797693134862315807e308"));
    EXPECT_EQ(a.value, std::numeric_limits<double>::max());
}

TEST_F(string_to_double, special)
{
    const double inf = std::numeric_limits<double>::infinity();

    EXPECT_EQ(to_double("inf"), inf);
    EXPECT_EQ(to_double("-inf"), -inf);
    EXPECT_EQ(to_double("+Infinity"), inf);
    EXPECT_EQ(to_double("-INFINITY"), -inf);
    EXPECT_TRUE(to_double("nan") != to_double("nan"));
    EXPECT_TRUE(to_double("NaN") != to_double("NaN"));
    EXPECT_TRUE(std::isnan(to_float<float>(" -nan")));

    const char* text = "infinit";
    eco::string_to_double<double> a(text);
    EXPECT_EQ(a.error, -4);
    EXPECT_EQ(a.value, inf);
    EXPECT_EQ(a.end, text + 3);

    text = "nano";
    EXPECT_FALSE(a.cast(text));
    EXPECT_EQ(a.end, text + 3);
    text = "-in";
    EXPECT_FALSE(a.cast(text));
    EXPECT_EQ(a.end, text + 1);

    // the text of the special values has no '\0' behind it.
    for (const char* special : { "inf", "infinity", "nan", "-INF", "NaN%",
        "Infinity%", "i", "in", "infi", "infinit", "n", "na", "+", "-n" })
    {
        const cast_test::exact_text exact(special);
        const eco::string_to_double<double> b(exact.view());
        const eco::string_to_double<double> c(special);
        EXPECT_EQ(b.error, c.error) << special;
        EXPECT_EQ(bits_of(b.value), bits_of(c.value)) << special;
    }
}

// "12.5%" is 0.125: the text of double_to_string with percent is cast back.
TEST_F(string_to_double, percent)
{
    EXPECT_EQ(to_double("12.5%"), 0.125);
    EXPECT_EQ(to_double("+50%"), 0.5);
    EXPECT_EQ(to_double("-0.5%"), -0.005);
    EXPECT_EQ(to_double("1E2%"), 1.0);
    EXPECT_EQ(to_double("0%"), 0.0);
    EXPECT_EQ(to_double("Infinity%"),
        std::numeric_limits<double>::infinity());
    EXPECT_EQ(to_float<float>("12.5%"), 0.125f);
    // the percent is a part of the decimal: it is rounded only once.
    EXPECT_EQ(to_double("7%"), 0.07);
    EXPECT_EQ(to_double("123456789012345678901234567890%"),
        1234567890123456789012345678.9);

    const char* text = "5%%";
    eco::string_to_double<double> a(text);
    EXPECT_EQ(a.error, -4);
    EXPECT_EQ(a.value, 0.05);
    EXPECT_EQ(a.end, text + 2);

    eco::double_to_string<double> conv(eco::double_format::mode_g, -1, 1);
    const double values[] = { 0.1234, -0.5, 1234.5, 1e-300, 1.5e300, 0.07 };
    for (double v : values)
    {
        conv.cast(v);
        EXPECT_EQ(to_double(conv.c_str()), v) << conv.c_str();
    }
}

TEST_F(string_to_double, float)
{
    const float inf = std::numeric_limits<float>::infinity();

    EXPECT_EQ(to_float<float>("0.1"), 0.1f);
    EXPECT_EQ(to_float<float>("-3.14"), -3.14f);
    EXPECT_EQ(to_float<float>("16777216"), 16777216.0f);
    // 2^24 + 1 is a halfway, and so is 2^24 + 3.
    EXPECT_EQ(to_float<float>("16777217"), 16777216.0f);
    EXPECT_EQ(to_float<float>("16777219"), 16777220.0f);
    EXPECT_EQ(to_float<float>("16777217.0000000000000000001"), 16777218.0f);
    // the nearest double of the text is a halfway of two floats: the text
    // must not be rounded twice (text -> double -> float).
    EXPECT_EQ(to_float<float>("1.00000017881393432617187499"), 1.0000001f);
    EXPECT_EQ(to_float<float>("1.000000178813934326171875"), 1.0000002f);

    EXPECT_EQ(to_float<float>("3.4028235e38"),
        std::numeric_limits<float>::max());
    EXPECT_EQ(to_float<float>("1.17549435e-38"),
        std::numeric_limits<float>::min());
    EXPECT_EQ(to_float<float>("1e-45"),
        std::numeric_limits<float>::denorm_min());
    EXPECT_EQ(to_float<float>("7e-46"), 0.0f);
    EXPECT_EQ(to_float<float>("1e-60"), 0.0f);
    EXPECT_EQ(to_float<float>("inf"), inf);

    eco::string_to_double<float> a("3.4028236e38");
    EXPECT_EQ(a.error, -5);
    EXPECT_EQ(a.value, inf);
    EXPECT_FALSE(a.cast("-1e39"));
    EXPECT_EQ(a.error, -5);
    EXPECT_EQ(a.value, -inf);
}


////////////////////////////////////////////////////////////////////////////////
// the powers of five are the same as the ones of fast_float: the shared table
// is rounded down, and pow5_low corrects the entries that are rounded up.
TEST_F(string_to_double, table)
{
    typedef eco::cast_detail::pow5_table<> table_t;
    typedef eco::lemire_detail::decimal_to_double<double> kernel_t;
    typedef fast_float::powers_template<> powers_t;
    const int min = int(powers_t::smallest_power_of_five);
    const int max = int(powers_t::largest_power_of_five);
    ASSERT_LE(int(table_t::min), min);
    ASSERT_GE(int(table_t::max), max);
    for (int q = min; q <= max; ++q)
    {
        const uint64_t* want = &powers_t::power_of_five_128[(q - min) * 2];
        ASSERT_EQ(table_t::get(q)[0], want[0]) << q;
        ASSERT_EQ(kernel_t::pow5_low(q, table_t::get(q)[1]), want[1]) << q;
    }

    // the parameters of the formats.
    typedef eco::lemire_detail::binary_format<double> d_t;
    typedef fast_float::binary_format<double> fd_t;
    ASSERT_EQ(int(d_t::mantissa_bits), fd_t::mantissa_explicit_bits());
    ASSERT_EQ(int(d_t::exponent_min), fd_t::minimum_exponent());
    ASSERT_EQ(int(d_t::exponent_inf), fd_t::infinite_power());
    ASSERT_EQ(int(d_t::pow10_min), fd_t::smallest_power_of_ten());
    ASSERT_EQ(int(d_t::pow10_max), fd_t::largest_power_of_ten());
    ASSERT_EQ(int(d_t::tie_pow10_min), fd_t::min_exponent_round_to_even());
    ASSERT_EQ(int(d_t::tie_pow10_max), fd_t::max_exponent_round_to_even());
    ASSERT_EQ(int(d_t::exact_pow10), fd_t::max_exponent_fast_path());
    typedef eco::lemire_detail::binary_format<float> f_t;
    typedef fast_float::binary_format<float> ff_t;
    ASSERT_EQ(int(f_t::mantissa_bits), ff_t::mantissa_explicit_bits());
    ASSERT_EQ(int(f_t::exponent_min), ff_t::minimum_exponent());
    ASSERT_EQ(int(f_t::exponent_inf), ff_t::infinite_power());
    ASSERT_EQ(int(f_t::pow10_min), ff_t::smallest_power_of_ten());
    ASSERT_EQ(int(f_t::pow10_max), ff_t::largest_power_of_ten());
    ASSERT_EQ(int(f_t::tie_pow10_min), ff_t::min_exponent_round_to_even());
    ASSERT_EQ(int(f_t::tie_pow10_max), ff_t::max_exponent_round_to_even());
    ASSERT_EQ(int(f_t::exact_pow10), ff_t::max_exponent_fast_path());
    for (int q = 0; q <= d_t::exact_pow10; ++q)
    {
        ASSERT_EQ(d_t::pow10(q), std::pow(10.0, q)) << q;
    }
    for (int q = 0; q <= f_t::exact_pow10; ++q)
    {
        ASSERT_EQ(f_t::pow10(q), static_cast<float>(std::pow(10.0, q))) << q;
    }
}


////////////////////////////////////////////////////////////////////////////////
// the big integer of the slow path: against the 128 bits integer, and
// against itself in the large numbers "x * 10^n == x * 5^n * 2^n".
TEST_F(string_to_double, bigint)
{
    typedef eco::lemire_detail::bigint bigint;
    typedef unsigned __int128 uint128_t;
    cast_test::random rand(50);
    const auto value = [](const bigint& a)
    {
        uint128_t v = 0;
        for (uint32_t i = a.m_size; i-- > 0; )
        {
            v = (v << 32) | a.m_limb[i];
        }
        return v;
    };

    const auto limbs = [](uint128_t v)
    {
        uint32_t n = 0;
        for (; v != 0; v >>= 32) { ++n; }
        return n;
    };

    for (int i = 0; i < 20000; ++i)
    {
        // "(x * 5^p * 2^s) * 10 + c" that fits in 128 bits.
        uint128_t want[2];
        bigint big[2] = { bigint(0), bigint(0) };
        for (int k = 0; k < 2; ++k)
        {
            const uint64_t x = rand.bits();
            const uint32_t s = static_cast<uint32_t>(rand(61));
            const uint32_t c = static_cast<uint32_t>(rand());
            const uint128_t limit = ~uint128_t{0} >> (s + 4);
            uint32_t p = 0;
            want[k] = x;
            for (; p < rand(28) && want[k] <= limit / 5; ++p)
            {
                want[k] *= 5;
            }
            want[k] = (want[k] << s) * 10 + c;

            big[k] = bigint(x);
            big[k].mul_pow5(p);
            big[k].mul_pow2(s);
            big[k].mul_add(10, c);
            ASSERT_TRUE(value(big[k]) == want[k]) << x << " " << p << " " << s;
            ASSERT_EQ(big[k].m_size, limbs(want[k])) << x << " " << p << " " << s;
        }
        const int order = (want[0] < want[1]) ? -1 : (want[0] > want[1]);
        ASSERT_EQ(bigint::compare(big[0], big[1]), order);
        ASSERT_EQ(bigint::compare(big[1], big[0]), -order);
        ASSERT_EQ(bigint::compare(big[0], big[0]), 0);
    }

    // large numbers: 10^n is 5^n * 2^n, up to 2800 bits.
    for (uint32_t n = 0; n <= 800; n += 1 + n / 16)
    {
        const uint64_t x = rand.bits() | 1;
        bigint a(x);
        for (uint32_t k = 0; k < n; ++k)
        {
            a.mul_add(10, 0);
        }
        bigint b(x);
        b.mul_pow5(n);
        b.mul_pow2(n);
        ASSERT_EQ(bigint::compare(a, b), 0) << n;
        bigint c(x);
        c.mul_pow2(n);
        c.mul_pow5(n);
        ASSERT_EQ(bigint::compare(a, c), 0) << n;
        // one more in the lowest limb, and one bit more.
        c.mul_add(1, 1);
        ASSERT_EQ(bigint::compare(a, c), -1) << n;
        ASSERT_EQ(bigint::compare(c, a), 1) << n;
        b.mul_pow2(1);
        ASSERT_EQ(bigint::compare(a, b), -1) << n;
        ASSERT_EQ(bigint::compare(b, c), 1) << n;
    }

    // the capacity: a number of 96 limbs is the largest one, a shift
    // across the capacity is ignored (the slow path never needs it).
    bigint top(1);
    top.mul_pow2(32 * (bigint::capacity - 1));
    ASSERT_EQ(top.m_size, uint32_t{bigint::capacity});
    ASSERT_EQ(top.m_limb[bigint::capacity - 1], 1u);
    ASSERT_EQ(top.m_limb[0], 0u);
    top.mul_pow2(32);
    ASSERT_EQ(top.m_size, uint32_t{bigint::capacity});

    // zero has no limb.
    bigint zero(0);
    zero.mul_pow5(20);
    zero.mul_pow2(100);
    ASSERT_EQ(zero.m_size, 0u);
    ASSERT_EQ(bigint::compare(zero, bigint(0)), 0);
    ASSERT_EQ(bigint::compare(zero, bigint(1)), -1);
}


////////////////////////////////////////////////////////////////////////////////
// kernel: every power of ten (every entry of the table, and the powers that
// are out of range) with numbers of every size, against fast_float and libc.
TEST_F(string_to_double, kernel)
{
    cast_test::random rand(51);
    mismatch bad;
    for (int64_t q = -360; q <= 320; ++q)
    {
        for (uint64_t w : kernel_numbers(rand))
        {
            check_kernel<double>(w, q, bad);
            check_kernel<float>(w, q, bad);
            check_decimal<double>(w, q, bad);
            if (q >= -80 && q <= 50)
            {
                check_decimal<float>(w, q, bad);
            }
        }
    }
    // an exponent that is far out of range.
    for (int64_t q : { INT64_MIN, -(int64_t{1} << 41), int64_t{-100000},
        int64_t{100000}, int64_t{1} << 41, INT64_MAX })
    {
        for (uint64_t w : { uint64_t{0}, uint64_t{1}, UINT64_MAX })
        {
            check_kernel<double>(w, q, bad);
            check_kernel<float>(w, q, bad);
        }
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// the halfway of two floats in 19 digits at most, and its neighbours.
TEST_F(string_to_double, halfway_short)
{
    cast_test::random rand(52);
    mismatch bad;
    halfway_short<double>(rand, bad);
    halfway_short<float>(rand, bad);
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// the exact decimal of the halfway of two floats (up to 767 digits), and its
// neighbours: the slow path of more than 19 digits.
TEST_F(string_to_double, halfway_long)
{
    if (std::numeric_limits<long double>::digits < 64)
    {
        printf("skipped: long double can't hold the halfway of two doubles\n");
        return;
    }
    cast_test::random rand(53);
    mismatch bad;

    // examples: the exact halfway is rounded to even.
    ASSERT_EQ(halfway(1.0), "1.00000000000000011102230246251565404236316680908203125e+00");
    ASSERT_EQ(halfway(1.0f), "1.000000059604644775390625e+00");

    for (uint64_t i = 0; i < cast_test::scaled(30000); ++i)
    {
        const double d = random_value(rand, double());
        const float f = random_value(rand, float());
        const std::string dh = halfway(d);
        const std::string fh = halfway(f);
        // the halfway itself: to even.
        check<double>(dh, bad);
        check<float>(fh, bad);
        check<double>(reshape(rand, dh), bad);
        check<float>(reshape(rand, fh), bad);
        // a neighbour of it
        check<double>(reshape(rand, mutate(rand, dh)), bad);
        check<float>(reshape(rand, mutate(rand, fh)), bad);
        // the halfway of two floats is a decimal of double too.
        check<double>(fh, bad);
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// random texts against libc and fast_float.
TEST_F(string_to_double, random)
{
    cast_test::random rand(54);
    mismatch bad;
    for (uint64_t i = 0; i < cast_test::scaled(300000); ++i)
    {
        check<double>(random_text<double>(rand), bad);
        check<float>(random_text<float>(rand), bad);
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// every prefix of a text is a text: the parser must stop at the end of it,
// wherever the end is (in a block of 8 digits, behind 'e', behind the sign).
TEST_F(string_to_double, prefix)
{
    const char* const texts[] = {
        "  -12345678.123456789012345678901234567890e-12 ",
        "+0.00000000000000000000001234567890123456789E+300x",
        "1234567890123456789012345678901234567890.5",
        "9007199254740993.00000000000000000000000000000000000000001e0",
        ".12345678123456781234e5", "1e+308", "1e-0000000000000000000324",
        "123456789012345678e-5", "1234.5678", "0.1e", "0.1e+", "0.1e-1.",
        "12345678", "1234567812345678", "123456781234", "1.2345678",
        "1.23456781234", "1.234567812345678", "1.2345678123456781234" };
    mismatch bad;
    for (const char* text : texts)
    {
        const std::string full = text;
        for (size_t size = 0; size <= full.size(); ++size)
        {
            check<double>(full.substr(0, size), bad);
            check<float>(full.substr(0, size), bad);
        }
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// float -> text -> float gives the float back: all the modes, with '+' and
// '%' of eco::double_to_string.
TEST_F(string_to_double, round_trip)
{
    cast_test::random rand(55);
    mismatch bad;
    for (uint64_t i = 0; i < cast_test::scaled(100000); ++i)
    {
        round_trip(random_value(rand, double()), bad);
        round_trip(random_value(rand, float()), bad);
        round_trip(cast_test::double_of(rand() & ~(uint64_t{1} << 62)), bad);
        round_trip(static_cast<double>(rand.bits()) / 100, bad);
    }
    const double inf = std::numeric_limits<double>::infinity();
    for (double v : { 0.0, -0.0, inf, -inf, 0.1, 1e23, 5e-324,
        1.7976931348623157e308 })
    {
        round_trip(v, bad);
        round_trip(static_cast<float>(v), bad);
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// all the values of float: the scientific and the shortest text of it are
// cast back to the same bits.
TEST_F(string_to_double, DISABLED_float_exhaustive)
{
    const uint32_t threads = 8;
    std::vector<uint64_t> fails(threads, 0);
    std::vector<std::thread> pool;
    for (uint32_t t = 0; t < threads; ++t)
    {
        pool.emplace_back([t, threads, &fails]()
        {
            eco::double_to_string<float> conv_e(eco::double_format::mode_e);
            eco::double_to_string<float> conv_g(eco::double_format::mode_g);
            const uint64_t span = (uint64_t{1} << 32) / threads;
            for (uint64_t bits = span * t; bits < span * (t + 1); ++bits)
            {
                const float v = cast_test::float_of(static_cast<uint32_t>(bits));
                if (std::isnan(v)) { continue; }
                conv_e.cast(v);
                const eco::string_to_double<float> e(
                    eco::string_view(conv_e.c_str(), conv_e.size()));
                conv_g.cast(v);
                const eco::string_to_double<float> g(
                    eco::string_view(conv_g.c_str(), conv_g.size()));
                fails[t] += (e.error != 0 || g.error != 0
                    || bits_of(e.value) != bits || bits_of(g.value) != bits);
            }
        });
    }
    for (std::thread& t : pool) { t.join(); }
    for (uint64_t f : fails)
    {
        EXPECT_EQ(f, 0u);
    }
}
