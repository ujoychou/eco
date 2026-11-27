/*******************************************************************************
@ name
    test_double_to_string.cpp

@ function
    Test eco::double_to_string (eco/cast/cast_double.hpp).
    example    : basic, extremes, fixedpoint, fixedpoint_limit, precision,
                 precision_limit, rounding, percent_positive, mode_g, float.
    oracle     : model_double, model_float (a model of the format rules in
                 this file, it works on decimal text), round_trip (strtod).
    exhaustive : DISABLED_float_exhaustive (all the values of float).

@ note
    The shortest digits of a number are the job of the Ryu kernel, it is
    tested by test_ryu_migration.cpp. The model here takes the shortest digits
    from the vendored upstream ryu, and applies the format rules (mode, prec,
    percent, positive, rounding) with simple text operations.

--------------------------------------------------------------------------------
@ [2026-11-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/cast/cast_double.hpp>
#include <cmath>
#include <limits>
#include <thread>
#include "cast_test.hpp"
#include "ryu/ryu_ref.h"


////////////////////////////////////////////////////////////////////////////////
class double_to_string : public ::testing::Test
{
public:
    struct format
    {
        int  mode;
        int  prec;
        bool percent;
        bool positive;
        int  rounding;
    };

    // decimal number: digits * 10^exp, the digits have no zero in front,
    // zero is "0".
    struct number
    {
        std::string digits;
        int exp;
    };

    // model: drop the last `drop` digits and round the number.
    static void round(number& x, int drop, int rounding)
    {
        const int size = static_cast<int>(x.digits.size());
        std::string keep = (drop < size) ? x.digits.substr(0, size - drop) : "0";
        const std::string rest = (drop <= size)
            ? x.digits.substr(size - drop)
            : std::string(drop - size, '0') + x.digits;

        // compare the dropped digits with the half "5000...".
        int half = (rest[0] > '5') - (rest[0] < '5');
        if (half == 0 && rest.find_first_not_of('0', 1) != std::string::npos)
        {
            half = 1;
        }
        const bool odd = ((keep.back() - '0') & 1) != 0;
        const bool up = (half > 0) || (half == 0
            && (rounding == eco::double_format::round_half_up || odd));
        if (up)
        {
            int i = static_cast<int>(keep.size()) - 1;
            for (; i >= 0 && keep[i] == '9'; --i) { keep[i] = '0'; }
            if (i >= 0) { ++keep[i]; }
            else        { keep.insert(keep.begin(), '1'); }
        }
        x.digits = keep;
        x.exp += drop;
    }

    // model: fixedpoint text "ddd[.ddd]".
    static std::string fixedpoint(number x, int prec, int rounding)
    {
        if (prec >= 0 && -x.exp > prec)
        {
            round(x, -x.exp - prec, rounding);
        }
        std::string text;
        if (x.exp >= 0)
        {
            text = x.digits;
            if (x.digits != "0") { text += std::string(x.exp, '0'); }
            if (prec > 0)        { text += "." + std::string(prec, '0'); }
            return text;
        }
        const size_t frac = static_cast<size_t>(-x.exp);
        std::string digits = x.digits;
        if (digits.size() <= frac)
        {
            digits.insert(0, frac - digits.size() + 1, '0');
        }
        text = digits.substr(0, digits.size() - frac) + "."
            + digits.substr(digits.size() - frac);
        if (prec > static_cast<int>(frac))
        {
            text += std::string(prec - frac, '0');
        }
        return text;
    }

    // model: scientific text "d[.ddd]E[-]exp".
    static std::string scientific(number x, int prec, int rounding)
    {
        const int size = static_cast<int>(x.digits.size());
        if (x.digits != "0" && prec >= 0 && size > prec + 1)
        {
            round(x, size - (prec + 1), rounding);
        }
        // 9.99 -> 10.0: the digit behind the last one is cut off.
        const int exp = (x.digits == "0")
            ? 0 : x.exp + static_cast<int>(x.digits.size()) - 1;
        std::string digits = x.digits;
        if (prec >= 0) { digits.resize(prec + 1, '0'); }
        std::string text(1, digits[0]);
        if (digits.size() > 1) { text += "." + digits.substr(1); }
        return text + "E" + std::to_string(exp);
    }

    // model: the text of a number, `shortest` is the text of upstream ryu:
    // "[-]d[.ddd]E[-]exp", "NaN", "[-]Infinity".
    static std::string model(
        const std::string& shortest, const format& f, int prec_max)
    {
        const int prec = (f.prec > prec_max) ? prec_max : f.prec;
        const std::string tail = f.percent ? "%" : "";
        if (shortest == "NaN") { return "NaN" + tail; }

        const bool negative = (shortest[0] == '-');
        const std::string sign = negative ? "-" : (f.positive ? "+" : "");
        const std::string abs = shortest.substr(negative ? 1 : 0);
        if (abs == "Infinity") { return sign + "Infinity" + tail; }

        // "d.dddE5" -> digits "dddd", exp 5 - 3.
        const size_t e = abs.find('E');
        number x;
        x.digits = abs.substr(0, 1) + (e > 2 ? abs.substr(2, e - 2) : "");
        x.exp = atoi(abs.c_str() + e + 1)
            - static_cast<int>(x.digits.size()) + 1;
        if (f.percent && x.digits != "0") { x.exp += 2; }

        const std::string sci = scientific(x, prec, f.rounding);
        const std::string fix = fixedpoint(x, prec, f.rounding);
        bool fixed = false;
        if (f.mode == eco::double_format::mode_f)
        {
            // the whole text is 24 chars at most.
            fixed = (sign.size() + fix.size() + tail.size() <= 24);
        }
        else if (f.mode == eco::double_format::mode_g)
        {
            fixed = (fix.size() <= sci.size());
        }
        return sign + (fixed ? fix : sci) + tail;
    }

    static std::string upstream(double v)
    {
        char buffer[64];
        return std::string(buffer, static_cast<size_t>(d2s_buffered_n(v, buffer)));
    }
    static std::string upstream(float v)
    {
        char buffer[64];
        return std::string(buffer, static_cast<size_t>(f2s_buffered_n(v, buffer)));
    }

    // eco: the text of a number.
    template<typename float_t>
    static std::string cast(float_t v, const format& f)
    {
        eco::double_to_string<float_t> conv(
            static_cast<eco::double_format::mode_t>(f.mode),
            static_cast<int8_t>(f.prec), f.percent, f.positive,
            static_cast<int8_t>(f.rounding));
        conv.cast(v);
        EXPECT_EQ(strlen(conv.c_str()), conv.size());
        // format() of a used object gives the same text.
        eco::double_to_string<float_t> used(eco::double_format::mode_f, 3, 1, 1);
        used.cast(static_cast<float_t>(-1.5));
        used.format(static_cast<eco::double_format::mode_t>(f.mode),
            static_cast<int8_t>(f.prec), f.percent, f.positive,
            static_cast<int8_t>(f.rounding));
        EXPECT_STREQ(used.cast(v).c_str(), conv.c_str());
        return std::string(conv.c_str(), conv.size());
    }

    static format random_format(cast_test::random& rand)
    {
        static const int precs[] = { -1, -1, -1, 0, 1, 2, 3, 4, 6, 8, 9, 10,
            12, 15, 16, 17, 18, 40, 127, -128 };
        return format{ static_cast<int>(1 + rand(3)), precs[rand(20)],
            rand(4) == 0, rand(4) == 0, static_cast<int>(rand(2)) };
    }

    // random numbers that are biased to the cases of the format rules.
    static double random_double(cast_test::random& rand)
    {
        const double sign = (rand(2) != 0) ? -1.0 : 1.0;
        std::string text;
        switch (rand(20))
        {
        case 0: case 1: case 2:         // random bits
            return cast_test::double_of(rand());
        case 3: case 4: case 5: case 6: case 7: case 8:
            // digits * 10^e in the range of fixedpoint
            text = nonzero(rand, 1 + rand(17)) + "e"
                + std::to_string(static_cast<int>(rand(70)) - 45);
            break;
        case 9: case 10: case 11: case 12:
            // human numbers: integer.fraction
            text = nonzero(rand, 1 + rand(12)) + "." + nonzero(rand, 1 + rand(8));
            if (rand(4) == 0)
            {
                text = "0." + std::string(rand(6), '0')
                    + nonzero(rand, 1 + rand(6));
            }
            break;
        case 13: case 14: case 15:      // ties: ...5, ...9995, ...25
            text = nonzero(rand, 1 + rand(8));
            switch (rand(4))
            {
            case 0: text += "5"; break;
            case 1: text += std::string(1 + rand(5), '9') + "5"; break;
            case 2: text = std::string(1 + rand(8), '9')
                        + (rand(2) != 0 ? "5" : "49"); break;
            default: text += "25"; break;
            }
            text += "e" + std::to_string(static_cast<int>(rand(40)) - 30);
            break;
        case 16:                        // integers
            return sign * static_cast<double>(rand.bits());
        case 17:                        // powers of ten and the neighbours
        {
            const double v = strtod(("1e" + std::to_string(
                static_cast<int>(rand(640)) - 325)).c_str(), nullptr);
            switch (rand(3))
            {
            case 0: return sign * v;
            case 1: return sign * std::nextafter(v, 0.0);
            default: return sign * std::nextafter(v, INFINITY);
            }
        }
        case 18:                        // special values
        {
            static const double values[] = { 0.0, -0.0, INFINITY, -INFINITY,
                NAN, -NAN, std::numeric_limits<double>::min(),
                std::numeric_limits<double>::max(),
                std::numeric_limits<double>::denorm_min(),
                -std::numeric_limits<double>::max(),
                0.5, 0.25, 0.05, 0.005, 0.15, 2.5, 3.5, 9.5, 99.5, 0.095,
                9.995, 999.95, 1e23, 1e24, 1e22, 1e21, 1e-20, 1e-21, 1e-22,
                1e-23, 123456789012345678.0, 2.2250738585072014e-308 };
            return values[rand(sizeof(values) / sizeof(values[0]))];
        }
        default:                        // around the limit of 24 chars
            text = nonzero(rand, 1 + rand(17)) + "e" + std::to_string(
                static_cast<int>(rand(16)) + (rand(2) != 0 ? 4 : -34));
            break;
        }
        return sign * strtod(text.c_str(), nullptr);
    }

    static float random_float(cast_test::random& rand)
    {
        if (rand(4) == 0)
        {
            return cast_test::float_of(static_cast<uint32_t>(rand()));
        }
        const float v = static_cast<float>(random_double(rand));
        // most of the large doubles are infinity as float.
        return (std::isinf(v) && rand(8) != 0)
            ? cast_test::float_of(static_cast<uint32_t>(rand())) : v;
    }

    // n digits, the first one isn't zero.
    static std::string nonzero(cast_test::random& rand, uint64_t n)
    {
        std::string text(1, static_cast<char>('1' + rand(9)));
        return text + rand.digits(n - 1);
    }

    // the text of every format rule is the same as the model.
    template<typename float_t>
    static void check_model(float_t v, cast_test::random& rand, int formats)
    {
        const int prec_max = (sizeof(float_t) == 8) ? 17 : 9;
        const std::string shortest = upstream(v);
        for (int k = 0; k < formats; ++k)
        {
            // the first three formats are the default of each mode.
            const format f = (k < 3)
                ? format{ k + 1, -1, false, false, 0 } : random_format(rand);
            const std::string text = cast(v, f);
            ASSERT_EQ(text, model(shortest, f, prec_max))
                << "value=" << shortest << " mode=" << f.mode << " prec="
                << f.prec << " percent=" << f.percent << " positive="
                << f.positive << " rounding=" << f.rounding;
            // sign + 19 digits + '.' + "E-308" + '%'
            ASSERT_LE(text.size(), 26u);
        }
    }
};


////////////////////////////////////////////////////////////////////////////////
TEST_F(double_to_string, basic)
{
    eco::double_to_string<double> conv;

    EXPECT_STREQ(conv.cast(0.0).c_str(),    "0E0");
    EXPECT_STREQ(conv.cast(-0.0).c_str(),   "-0E0");
    EXPECT_STREQ(conv.cast(1.0).c_str(),    "1E0");
    EXPECT_STREQ(conv.cast(-1.0).c_str(),   "-1E0");
    EXPECT_STREQ(conv.cast(0.5).c_str(),    "5E-1");
    EXPECT_STREQ(conv.cast(1.5).c_str(),    "1.5E0");
    EXPECT_STREQ(conv.cast(0.1).c_str(),    "1E-1");
    EXPECT_STREQ(conv.cast(123.456).c_str(),"1.23456E2");
    EXPECT_STREQ(conv.cast(1e10).c_str(),   "1E10");
    EXPECT_STREQ(conv.cast(1e-10).c_str(),  "1E-10");
    EXPECT_STREQ(conv.cast(1.0/0.0).c_str(),  "Infinity");
    EXPECT_STREQ(conv.cast(-1.0/0.0).c_str(), "-Infinity");
    EXPECT_STREQ(conv.cast(std::numeric_limits<double>::quiet_NaN()).c_str(),
        "NaN");
    EXPECT_STREQ(conv.cast(-std::numeric_limits<double>::quiet_NaN()).c_str(),
        "NaN");

    // size() is the size of the text.
    EXPECT_EQ(conv.cast(123.456).size(), 9u);
    EXPECT_EQ(conv.cast(0.0).size(), 3u);
}

TEST_F(double_to_string, extremes)
{
    eco::double_to_string<double> conv;

    EXPECT_STREQ(conv.cast(2.2250738585072014e-308).c_str(),
        "2.2250738585072014E-308");
    EXPECT_STREQ(conv.cast(1.7976931348623157e+308).c_str(),
        "1.7976931348623157E308");
    // smallest positive subnormal
    EXPECT_STREQ(conv.cast(5e-324).c_str(), "5E-324");
    // 17 digits
    EXPECT_STREQ(conv.cast(0.1 + 0.2).c_str(), "3.0000000000000004E-1");
    EXPECT_STREQ(conv.cast(-1.2345678901234567e+300).c_str(),
        "-1.2345678901234567E300");
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(double_to_string, fixedpoint)
{
    eco::double_to_string<double> f(eco::double_format::mode_f);

    EXPECT_STREQ(f.cast(123.456).c_str(), "123.456");
    EXPECT_STREQ(f.cast(1e10).c_str(),   "10000000000");
    EXPECT_STREQ(f.cast(-0.00314).c_str(), "-0.00314");
    EXPECT_STREQ(f.cast(1234.5).c_str(), "1234.5");
    EXPECT_STREQ(f.cast(0.5).c_str(),    "0.5");
    EXPECT_STREQ(f.cast(42.0).c_str(),   "42");
    EXPECT_STREQ(f.cast(0.0).c_str(),    "0");
    EXPECT_STREQ(f.cast(-0.0).c_str(),   "-0");
    EXPECT_STREQ(f.cast(1.0/0.0).c_str(), "Infinity");
    EXPECT_STREQ(f.cast(-1.0/0.0).c_str(), "-Infinity");
    EXPECT_STREQ(f.cast(std::numeric_limits<double>::quiet_NaN()).c_str(),
        "NaN");
    EXPECT_STREQ(f.cast(9007199254740991.0).c_str(), "9007199254740991");
    EXPECT_STREQ(f.cast(0.1 + 0.2).c_str(), "0.30000000000000004");
}

// mode_f: a text longer than 24 chars is written in scientific.
TEST_F(double_to_string, fixedpoint_limit)
{
    eco::double_to_string<double> f(eco::double_format::mode_f);

    // 24 chars is fixedpoint, 25 chars is scientific.
    EXPECT_STREQ(f.cast(1e23).c_str(),  "100000000000000000000000");
    EXPECT_STREQ(f.cast(1e24).c_str(),  "1E24");
    EXPECT_STREQ(f.cast(1.234e-19).c_str(), "0.0000000000000000001234");
    EXPECT_STREQ(f.cast(1.234e-20).c_str(), "1.234E-20");
    EXPECT_STREQ(f.cast(123456.78901234567).c_str(), "123456.78901234567");

    // the sign and '%' are counted too.
    EXPECT_STREQ(f.cast(-1e22).c_str(), "-10000000000000000000000");
    EXPECT_STREQ(f.cast(-1e23).c_str(), "-1E23");
    f.format(eco::double_format::mode_f, -1, 0, 1);
    EXPECT_STREQ(f.cast(1e22).c_str(),  "+10000000000000000000000");
    EXPECT_STREQ(f.cast(1e23).c_str(),  "+1E23");
    f.format(eco::double_format::mode_f, -1, 1);
    EXPECT_STREQ(f.cast(1e20).c_str(),  "10000000000000000000000%");
    EXPECT_STREQ(f.cast(1e21).c_str(),  "1E23%");

    // prec makes the text longer.
    f.format(eco::double_format::mode_f, 2);
    EXPECT_STREQ(f.cast(1e20).c_str(),  "100000000000000000000.00");
    EXPECT_STREQ(f.cast(1e21).c_str(),  "1.00E21");

    f.format(eco::double_format::mode_f);
    EXPECT_STREQ(f.cast(std::numeric_limits<double>::max()).c_str(),
        "1.7976931348623157E308");
    EXPECT_STREQ(f.cast(5e-324).c_str(), "5E-324");
    EXPECT_EQ(f.size(), 6u);
}

TEST_F(double_to_string, precision)
{
    eco::double_to_string<double> f2(eco::double_format::mode_f, 2);
    EXPECT_STREQ(f2.cast(1234.5).c_str(), "1234.50");
    EXPECT_STREQ(f2.cast(1e10).c_str(),   "10000000000.00");
    EXPECT_STREQ(f2.cast(0.0).c_str(),    "0.00");
    EXPECT_STREQ(f2.cast(-0.0).c_str(),   "-0.00");
    EXPECT_STREQ(f2.cast(0.001).c_str(),  "0.00");
    EXPECT_STREQ(f2.cast(-0.001).c_str(), "-0.00");
    EXPECT_STREQ(f2.cast(0.005).c_str(),  "0.01");
    EXPECT_STREQ(f2.cast(3.14159).c_str(), "3.14");

    eco::double_to_string<double> f0(eco::double_format::mode_f, 0);
    EXPECT_STREQ(f0.cast(1234.5).c_str(), "1235");
    EXPECT_STREQ(f0.cast(0.4).c_str(),    "0");
    EXPECT_STREQ(f0.cast(0.5).c_str(),    "1");

    eco::double_to_string<double> e2(eco::double_format::mode_e, 2);
    EXPECT_STREQ(e2.cast(123.456).c_str(), "1.23E2");
    EXPECT_STREQ(e2.cast(1.0).c_str(),     "1.00E0");
    EXPECT_STREQ(e2.cast(0.0).c_str(),     "0.00E0");

    eco::double_to_string<double> e0(eco::double_format::mode_e, 0);
    EXPECT_STREQ(e0.cast(123.456).c_str(), "1E2");
}

// prec is limited to the max digits of the type: double 17, float 9.
TEST_F(double_to_string, precision_limit)
{
    EXPECT_EQ(int(eco::double_to_string<double>::prec_max), 17);
    EXPECT_EQ(int(eco::double_to_string<float>::prec_max), 9);

    eco::double_to_string<double> d(eco::double_format::mode_f, 127);
    EXPECT_STREQ(d.cast(1.5).c_str(), "1.50000000000000000");
    d.format(eco::double_format::mode_e, 100);
    EXPECT_STREQ(d.cast(1.5).c_str(), "1.50000000000000000E0");
    // the longest text is 26 chars.
    d.format(eco::double_format::mode_e, 100, 1);
    EXPECT_STREQ(d.cast(-2.2250738585072014e-308).c_str(),
        "-2.22507385850720140E-306%");
    EXPECT_EQ(d.size(), 26u);

    eco::double_to_string<float> f(eco::double_format::mode_f, 127);
    EXPECT_STREQ(f.cast(1.5f).c_str(), "1.500000000");
    f.format(eco::double_format::mode_e, 100);
    EXPECT_STREQ(f.cast(1.5f).c_str(), "1.500000000E0");
}

TEST_F(double_to_string, rounding)
{
    eco::double_to_string<double> up(
        eco::double_format::mode_f, 1, 0, 0,
        eco::double_format::round_half_up);
    eco::double_to_string<double> even(
        eco::double_format::mode_f, 1, 0, 0,
        eco::double_format::round_half_even);

    EXPECT_STREQ(up.cast(0.25).c_str(),   "0.3");
    EXPECT_STREQ(even.cast(0.25).c_str(), "0.2");
    EXPECT_STREQ(up.cast(0.35).c_str(),   "0.4");
    EXPECT_STREQ(even.cast(0.35).c_str(), "0.4");
    EXPECT_STREQ(up.cast(0.05).c_str(),   "0.1");
    EXPECT_STREQ(even.cast(0.05).c_str(), "0.0");
    EXPECT_STREQ(up.cast(-0.25).c_str(),  "-0.3");
    EXPECT_STREQ(even.cast(-0.25).c_str(), "-0.2");
    EXPECT_STREQ(even.cast(0.251).c_str(), "0.3");
    EXPECT_STREQ(up.cast(0.249).c_str(),  "0.2");
    EXPECT_STREQ(up.cast(9.99).c_str(),   "10.0");
    EXPECT_STREQ(up.cast(999.95).c_str(), "1000.0");

    eco::double_to_string<double> sup(
        eco::double_format::mode_e, 1, 0, 0,
        eco::double_format::round_half_up);
    eco::double_to_string<double> seven(
        eco::double_format::mode_e, 1, 0, 0,
        eco::double_format::round_half_even);

    EXPECT_STREQ(sup.cast(2.25).c_str(),   "2.3E0");
    EXPECT_STREQ(seven.cast(2.25).c_str(), "2.2E0");
    EXPECT_STREQ(seven.cast(2.35).c_str(), "2.4E0");
    EXPECT_STREQ(sup.cast(9.99).c_str(),   "1.0E1");

    // the shortest decimal is rounded, not the binary value: 2.675 is
    // 2.67499999999999982236431605997495353221893310546875 in binary, printf
    // rounds it to 2.67.
    eco::double_to_string<double> up2(eco::double_format::mode_f, 2);
    EXPECT_STREQ(up2.cast(2.675).c_str(), "2.68");
    EXPECT_STREQ(up2.cast(1.005).c_str(), "1.01");
    char text[32];
    snprintf(text, sizeof(text), "%.2f", 2.675);
    EXPECT_STREQ(text, "2.67");
}

TEST_F(double_to_string, percent_positive)
{
    eco::double_to_string<double> p(
        eco::double_format::mode_f, -1, 1, 1);
    EXPECT_STREQ(p.cast(1234.5).c_str(), "+123450%");
    EXPECT_STREQ(p.cast(0.1234).c_str(), "+12.34%");
    EXPECT_STREQ(p.cast(-0.5).c_str(),   "-50%");
    EXPECT_STREQ(p.cast(0.0).c_str(),    "+0%");
    EXPECT_STREQ(p.cast(1.0/0.0).c_str(), "+Infinity%");
    EXPECT_STREQ(p.cast(std::numeric_limits<double>::quiet_NaN()).c_str(),
        "NaN%");

    eco::double_to_string<double> p2(
        eco::double_format::mode_f, 2, 1);
    EXPECT_STREQ(p2.cast(1234.5).c_str(), "123450.00%");
    EXPECT_STREQ(p2.cast(0.123456).c_str(), "12.35%");

    eco::double_to_string<double> pe(
        eco::double_format::mode_e, 2, 1);
    EXPECT_STREQ(pe.cast(1234.5).c_str(), "1.23E5%");

    eco::double_to_string<double> pos(eco::double_format::mode_e, -1, 0, 1);
    EXPECT_STREQ(pos.cast(1.5).c_str(),  "+1.5E0");
    EXPECT_STREQ(pos.cast(-1.5).c_str(), "-1.5E0");
    EXPECT_STREQ(pos.cast(0.0).c_str(),  "+0E0");
    EXPECT_STREQ(pos.cast(-0.0).c_str(), "-0E0");
}

// mode_g: the shorter one of fixedpoint and scientific, fixedpoint if equal.
TEST_F(double_to_string, mode_g)
{
    eco::double_to_string<double> g(eco::double_format::mode_g);

    EXPECT_STREQ(g.cast(0.0).c_str(),     "0");
    EXPECT_STREQ(g.cast(123.456).c_str(), "123.456");
    EXPECT_STREQ(g.cast(1e20).c_str(),    "1E20");
    EXPECT_STREQ(g.cast(1e-7).c_str(),    "1E-7");
    EXPECT_STREQ(g.cast(1000.0).c_str(),  "1E3");
    EXPECT_STREQ(g.cast(100.0).c_str(),   "100");
    EXPECT_STREQ(g.cast(0.01).c_str(),    "0.01");
    EXPECT_STREQ(g.cast(0.001).c_str(),   "1E-3");
    EXPECT_STREQ(g.cast(-1234.5).c_str(), "-1234.5");
    EXPECT_STREQ(g.cast(1.7976931348623157e308).c_str(),
        "1.7976931348623157E308");

    g.format(eco::double_format::mode_g, 2);
    EXPECT_STREQ(g.cast(123.456).c_str(), "123.46");
    EXPECT_STREQ(g.cast(123456.0).c_str(), "1.23E5");
}

TEST_F(double_to_string, float)
{
    eco::double_to_string<float> f;

    EXPECT_STREQ(f.cast(0.1f).c_str(), "1E-1");
    EXPECT_STREQ(f.cast(1.5f).c_str(), "1.5E0");
    EXPECT_STREQ(f.cast(std::numeric_limits<float>::max()).c_str(),
        "3.4028235E38");
    EXPECT_STREQ(f.cast(std::numeric_limits<float>::denorm_min()).c_str(),
        "1E-45");
    EXPECT_STREQ(f.cast(std::numeric_limits<float>::infinity()).c_str(),
        "Infinity");
    EXPECT_STREQ(f.cast(std::numeric_limits<float>::quiet_NaN()).c_str(),
        "NaN");
    EXPECT_STREQ(f.cast(-0.0f).c_str(), "-0E0");

    f.format(eco::double_format::mode_f);
    EXPECT_STREQ(f.cast(0.1f).c_str(),      "0.1");
    EXPECT_STREQ(f.cast(16777216.0f).c_str(), "16777216");
    EXPECT_STREQ(f.cast(-3.14f).c_str(),    "-3.14");

    f.format(eco::double_format::mode_g, 2, 1, 1);
    EXPECT_STREQ(f.cast(0.12345f).c_str(),  "+12.35%");
}


////////////////////////////////////////////////////////////////////////////////
// random numbers in random formats against the model.
TEST_F(double_to_string, model_double)
{
    cast_test::random rand(41);
    for (uint64_t i = 0; i < cast_test::scaled(60000); ++i)
    {
        check_model(random_double(rand), rand, 12);
    }
}

TEST_F(double_to_string, model_float)
{
    cast_test::random rand(42);
    for (uint64_t i = 0; i < cast_test::scaled(60000); ++i)
    {
        check_model(random_float(rand), rand, 12);
    }
}

// every combination of the format rules on the numbers of the rules.
TEST_F(double_to_string, model_formats)
{
    const double values[] = { 0.0, -0.0, 1.0, -1.5, 0.5, 0.05, 0.25, 2.5,
        9.5, 9.95, 9.995, 99.5, 999.95, 0.095, 0.0095, 1234.5, 0.1234,
        123456789.125, 1e21, 1e22, 1e23, 1e24, -1e22, -1e23, 1e-5, 1e-20,
        1.234e-19, 1.234e-20, 0.1 + 0.2, 5e-324, 1.7976931348623157e308,
        2.2250738585072014e-308, 9007199254740993.0, 99999999999999990000.0,
        INFINITY, -INFINITY, NAN };
    for (double v : values)
    {
        const std::string shortest = upstream(v);
        const std::string shortest_float = upstream(static_cast<float>(v));
        for (int mode = 1; mode <= 3; ++mode)
        {
            for (int prec = -1; prec <= 19; ++prec)
            {
                for (int flags = 0; flags < 8; ++flags)
                {
                    const format f = { mode, prec,
                        (flags & 1) != 0, (flags & 2) != 0, flags >> 2 };
                    ASSERT_EQ(cast(v, f), model(shortest, f, 17))
                        << shortest << " mode=" << mode << " prec=" << prec
                        << " flags=" << flags;
                    ASSERT_EQ(cast(static_cast<float>(v), f),
                        model(shortest_float, f, 9))
                        << shortest_float << " mode=" << mode << " prec="
                        << prec << " flags=" << flags;
                }
            }
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// prec = -1: the text gives the number back in all the modes (libc).
TEST_F(double_to_string, round_trip)
{
    cast_test::random rand(43);
    eco::double_to_string<double> convs[] = {
        eco::double_to_string<double>(eco::double_format::mode_e),
        eco::double_to_string<double>(eco::double_format::mode_f),
        eco::double_to_string<double>(eco::double_format::mode_g),
        eco::double_to_string<double>(eco::double_format::mode_g, -1, 0, 1) };
    eco::double_to_string<float> fconvs[] = {
        eco::double_to_string<float>(eco::double_format::mode_e),
        eco::double_to_string<float>(eco::double_format::mode_f),
        eco::double_to_string<float>(eco::double_format::mode_g),
        eco::double_to_string<float>(eco::double_format::mode_g, -1, 0, 1) };

    for (uint64_t i = 0; i < cast_test::scaled(100000); ++i)
    {
        const double d = (i % 2 == 0)
            ? cast_test::double_of(rand()) : random_double(rand);
        const float f = (i % 2 == 0)
            ? cast_test::float_of(static_cast<uint32_t>(rand()))
            : random_float(rand);
        for (int k = 0; k < 4; ++k)
        {
            if (!std::isnan(d))
            {
                convs[k].cast(d);
                ASSERT_EQ(cast_test::bits_of(strtod(convs[k].c_str(), nullptr)),
                    cast_test::bits_of(d)) << convs[k].c_str();
                ASSERT_EQ(strlen(convs[k].c_str()), convs[k].size());
            }
            if (!std::isnan(f))
            {
                fconvs[k].cast(f);
                ASSERT_EQ(cast_test::bits_of(strtof(fconvs[k].c_str(), nullptr)),
                    cast_test::bits_of(f)) << fconvs[k].c_str();
                ASSERT_EQ(strlen(fconvs[k].c_str()), fconvs[k].size());
            }
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// all the values of float: the scientific text is the same as upstream ryu,
// and the shortest text (mode_g) is the same as the model.
TEST_F(double_to_string, DISABLED_float_exhaustive)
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
            const format g = { eco::double_format::mode_g, -1, false, false, 0 };
            char buffer[64];
            const uint64_t span = (uint64_t{1} << 32) / threads;
            for (uint64_t bits = span * t; bits < span * (t + 1); ++bits)
            {
                const float v = cast_test::float_of(static_cast<uint32_t>(bits));
                const size_t size =
                    static_cast<size_t>(f2s_buffered_n(v, buffer));
                conv_e.cast(v);
                fails[t] += (conv_e.size() != size
                    || memcmp(conv_e.c_str(), buffer, size) != 0);
                // the model is slow: one of 64 values.
                if (bits % 64 == t)
                {
                    conv_g.cast(v);
                    fails[t] += (model(std::string(buffer, size), g, 9)
                        != conv_g.c_str());
                }
            }
        });
    }
    for (std::thread& t : pool) { t.join(); }
    for (uint64_t f : fails)
    {
        EXPECT_EQ(f, 0u);
    }
}
