/*******************************************************************************
@ name
    test_ryu_migration.cpp

@ function
    eco/cast/cast_double_ryu.hpp and cast_float_ryu.hpp are migrated from
    ulfjack/ryu (d2s.c, f2s.c and their headers are merged into one header).
    This file finds the errors of the migration: the unmodified upstream code
    in test/unit/cast/ryu is the oracle, and every migrated part is compared
    with its upstream part.
    tables     : the four tables of powers of 5, every entry.
    helpers    : log10_pow2, pow5_bits, mul_shift, pow5_factor ...
    core       : d2d / f2d on structured values (every binary exponent with
                 the mantissas that select each path of the algorithm), short
                 decimals and random values.
    text       : decode + format against upstream d2s / f2s.
    exhaustive : DISABLED_f2d_exhaustive (all the values of float).

@ note
    A random test alone isn't enough here: a wrong low bit in a table entry or
    a wrong branch for a rare path changes very few results (an upstream bug
    of this kind showed up in 19 of 5 million random doubles). So the tables
    are compared directly, and the paths are selected on purpose.

--------------------------------------------------------------------------------
@ [2026-11-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <cmath>
#include <cstdint>
#include <cstring>
#include <limits>
#include <thread>

// the tables and helpers of the migrated code are private: open them for
// this file only. The standard headers are included above on purpose.
#define private public
#include <eco/cast/cast_double_ryu.hpp>
#include <eco/cast/cast_float_ryu.hpp>
#undef private

#include <eco/cast/cast_double.hpp>
#include "cast_test.hpp"
#include "ryu/ryu_ref.h"

using eco::ryu_detail::decimal;
using eco::ryu_detail::decimal_kind;
using eco::ryu_detail::double_to_decimal;
using eco::ryu_detail::float_to_decimal;
using eco::ryu_detail::number_to_decimal;


////////////////////////////////////////////////////////////////////////////////
class ryu_migration : public ::testing::Test
{
public:
    typedef cast_test::mismatch mismatch;

    static std::string upstream_d2s(double value)
    {
        char buffer[64];
        const int length = d2s_buffered_n(value, buffer);
        return std::string(buffer, static_cast<size_t>(length));
    }

    static std::string upstream_f2s(float value)
    {
        char buffer[64];
        const int length = f2s_buffered_n(value, buffer);
        return std::string(buffer, static_cast<size_t>(length));
    }

    // Format a decoded decimal exactly like the upstream d2s/f2s output:
    // "[-]d[.ddd]E[-]exp", "NaN", "Infinity", "-0E0", ...
    static std::string format(const decimal& value)
    {
        if (value.kind == decimal_kind::nan)
        {
            return "NaN";
        }
        if (value.kind == decimal_kind::infinity)
        {
            return value.negative ? "-Infinity" : "Infinity";
        }
        if (value.kind == decimal_kind::zero)
        {
            return value.negative ? "-0E0" : "0E0";
        }

        const std::string digits = std::to_string(value.mantissa);
        std::string out;
        if (value.negative)
        {
            out.push_back('-');
        }
        out.push_back(digits[0]);
        if (digits.size() > 1)
        {
            out.push_back('.');
            out.append(digits, 1, std::string::npos);
        }
        const int32_t exponent =
            value.exponent + static_cast<int32_t>(digits.size()) - 1;
        out.push_back('E');
        out += std::to_string(exponent);
        return out;
    }

    template<typename float_t>
    static std::string eco_text(float_t value)
    {
        eco::double_to_string<float_t> conv;
        conv.cast(value);
        return std::string(conv.c_str(), conv.size());
    }

public:
    // core of double: a finite and non-zero value.
    static void check_d2d(uint64_t bits, mismatch& bad)
    {
        const uint64_t mantissa = bits & ((uint64_t{1} << 52) - 1);
        const uint32_t exponent = static_cast<uint32_t>(bits >> 52) & 0x7FF;
        if (exponent == 0x7FF || (exponent == 0 && mantissa == 0))
        {
            return;
        }
        uint64_t ref_mantissa = 0;
        int32_t  ref_exponent = 0;
        ryu_ref_d2d(mantissa, exponent, &ref_mantissa, &ref_exponent);
        const double_to_decimal::result value =
            double_to_decimal::d2d(mantissa, exponent);
        if (value.mantissa != ref_mantissa || value.exponent != ref_exponent)
        {
            bad.add() << "bits=" << std::hex << bits << std::dec
                << " eco=" << value.mantissa << "E" << value.exponent
                << " ref=" << ref_mantissa << "E" << ref_exponent;
        }
    }

    // core of float: a finite and non-zero value.
    static void check_f2d(uint32_t bits, mismatch& bad)
    {
        const uint32_t mantissa = bits & ((1u << 23) - 1);
        const uint32_t exponent = (bits >> 23) & 0xFF;
        if (exponent == 0xFF || (exponent == 0 && mantissa == 0))
        {
            return;
        }
        uint32_t ref_mantissa = 0;
        int32_t  ref_exponent = 0;
        ryu_ref_f2d(mantissa, exponent, &ref_mantissa, &ref_exponent);
        const float_to_decimal::result value =
            float_to_decimal::f2d(mantissa, exponent);
        if (value.mantissa != ref_mantissa || value.exponent != ref_exponent)
        {
            bad.add() << "bits=" << std::hex << bits << std::dec
                << " eco=" << value.mantissa << "E" << value.exponent
                << " ref=" << ref_mantissa << "E" << ref_exponent;
        }
    }

    // text of double: decode (sign, zero, infinity, nan, the integer fast
    // path) + core, and the text of eco::double_to_string.
    static void check_text(double value, mismatch& bad)
    {
        const std::string want = upstream_d2s(value);
        const std::string core = format(double_to_decimal::cast(value));
        const std::string text = eco_text(value);
        if (core != want || text != want)
        {
            bad.add() << "bits=" << std::hex << cast_test::bits_of(value)
                << std::dec << " eco=" << core << " text=" << text
                << " ref=" << want;
        }
    }

    static void check_text(float value, mismatch& bad)
    {
        const std::string want = upstream_f2s(value);
        const std::string core = format(float_to_decimal::cast(value));
        const std::string wide = format(
            float_to_decimal::cast(static_cast<double>(value)));
        const std::string text = eco_text(value);
        if (core != want || wide != want || text != want)
        {
            bad.add() << "bits=" << std::hex << cast_test::bits_of(value)
                << std::dec << " eco=" << core << " text=" << text
                << " ref=" << want;
        }
    }

public:
    // Mantissas of double that select the paths of d2d for one exponent:
    // 1. edges: 0 (the lower interval is half as wide, except the smallest
    //    exponents), 1, max: the neighbours of a power of two.
    // 2. even/odd: the bounds of the interval are accepted only if even.
    // 3. trailing zero bits: multiple_of_pow2, exact binary fractions.
    // 4. multiples of 5^k: multiple_of_pow5 of the value and of its bounds
    //    (value - 1/2 ulp, value + 1/2 ulp).
    static std::vector<uint64_t> double_mantissas(cast_test::random& rand)
    {
        const uint64_t hidden = uint64_t{1} << 52;
        const uint64_t mask = hidden - 1;
        std::vector<uint64_t> list = { 0, 1, 2, 3, 4, 5, mask, mask - 1,
            hidden >> 1, (hidden >> 1) - 1, (hidden >> 1) + 1,
            0x5555555555555ull, 0xAAAAAAAAAAAAAull };
        for (int zeros = 1; zeros < 52; zeros += 3)
        {
            list.push_back((rand() << zeros) & mask);
        }
        uint64_t pow5 = 1;
        for (int k = 1; k <= 22; ++k)
        {
            pow5 *= 5;
            // m2 = hidden | mantissa; 4 * m2 + d is a multiple of 5^k,
            // d = 0: value, -2 and -1: lower bound, +2: upper bound.
            for (int d : { 0, -2, -1, 2 })
            {
                const uint64_t mv = (4 * (hidden + rand(hidden)) + pow5)
                    / pow5 * pow5;
                const uint64_t m2 = (mv - static_cast<uint64_t>(d)) / 4;
                if (m2 >= hidden && m2 < 2 * hidden)
                {
                    list.push_back(m2 & mask);
                }
            }
        }
        for (int i = 0; i < 8; ++i)
        {
            list.push_back(rand() & mask);
        }
        return list;
    }

    static std::vector<uint32_t> float_mantissas(cast_test::random& rand)
    {
        const uint32_t hidden = 1u << 23;
        const uint32_t mask = hidden - 1;
        std::vector<uint32_t> list = { 0, 1, 2, 3, 4, 5, mask, mask - 1,
            hidden >> 1, (hidden >> 1) - 1, (hidden >> 1) + 1,
            0x555555u, 0x2AAAAAu };
        for (int zeros = 1; zeros < 23; ++zeros)
        {
            list.push_back(static_cast<uint32_t>(rand() << zeros) & mask);
        }
        uint32_t pow5 = 1;
        for (int k = 1; k <= 10; ++k)
        {
            pow5 *= 5;
            for (int d : { 0, -2, -1, 2 })
            {
                const uint32_t mv = static_cast<uint32_t>(
                    (4 * (hidden + rand(hidden)) + pow5) / pow5 * pow5);
                const uint32_t m2 = (mv - static_cast<uint32_t>(d)) / 4;
                if (m2 >= hidden && m2 < 2 * hidden)
                {
                    list.push_back(m2 & mask);
                }
            }
        }
        for (int i = 0; i < 16; ++i)
        {
            list.push_back(static_cast<uint32_t>(rand()) & mask);
        }
        return list;
    }

    // a short decimal "digits * 10^exp": its shortest text has few digits,
    // so many digits are removed (the loops of trailing zeros), and the
    // value is often on a bound of the interval of its neighbour.
    static std::string short_decimal(cast_test::random& rand, int exp_range)
    {
        std::string text;
        text += static_cast<char>('1' + rand(9));
        text += rand.digits(rand(17));
        switch (rand(6))
        {
        case 0: text += "5"; break;
        case 1: text += std::string(1 + rand(4), '9') + "5"; break;
        case 2: text += std::string(1 + rand(6), '0'); break;
        }
        text += "e";
        text += std::to_string(static_cast<int>(rand(2 * exp_range + 1)) - exp_range);
        return text;
    }
};


////////////////////////////////////////////////////////////////////////////////
// every entry of the tables is the same as upstream.
TEST_F(ryu_migration, tables)
{
    int rows = 0;
    const uint64_t* ref = ryu_ref_double_pow5_inv_split(&rows);
    ASSERT_EQ(rows, int(double_to_decimal::kPow5InvTableSize));
    for (int i = 0; i < rows; ++i)
    {
        ASSERT_EQ(double_to_decimal::pow5_inv_split()[i][0], ref[i * 2]) << i;
        ASSERT_EQ(double_to_decimal::pow5_inv_split()[i][1], ref[i * 2 + 1]) << i;
    }

    ref = ryu_ref_double_pow5_split(&rows);
    ASSERT_EQ(rows, int(double_to_decimal::kPow5TableSize));
    for (int i = 0; i < rows; ++i)
    {
        ASSERT_EQ(double_to_decimal::pow5_split()[i][0], ref[i * 2]) << i;
        ASSERT_EQ(double_to_decimal::pow5_split()[i][1], ref[i * 2 + 1]) << i;
    }

    int size = 0;
    ref = ryu_ref_float_pow5_inv_split(&size);
    ASSERT_EQ(size, int(float_to_decimal::kPow5InvTableSize));
    for (int i = 0; i < size; ++i)
    {
        ASSERT_EQ(float_to_decimal::pow5_inv_split()[i], ref[i]) << i;
    }

    ref = ryu_ref_float_pow5_split(&size);
    ASSERT_EQ(size, int(float_to_decimal::kPow5TableSize));
    for (int i = 0; i < size; ++i)
    {
        ASSERT_EQ(float_to_decimal::pow5_split()[i], ref[i]) << i;
    }

    // the constants of the format.
    ASSERT_EQ(int(double_to_decimal::kMantissaBits), 52);
    ASSERT_EQ(int(double_to_decimal::kExponentBits), 11);
    ASSERT_EQ(int(double_to_decimal::kBias), 1023);
    ASSERT_EQ(int(double_to_decimal::kPow5InvBitcount), 125);
    ASSERT_EQ(int(double_to_decimal::kPow5Bitcount), 125);
    ASSERT_EQ(int(float_to_decimal::kMantissaBits), 23);
    ASSERT_EQ(int(float_to_decimal::kExponentBits), 8);
    ASSERT_EQ(int(float_to_decimal::kBias), 127);
    ASSERT_EQ(int(float_to_decimal::kPow5InvBitcount), 59);
    ASSERT_EQ(int(float_to_decimal::kPow5Bitcount), 61);
}


////////////////////////////////////////////////////////////////////////////////
// the helpers of double on their whole range.
TEST_F(ryu_migration, helpers_double)
{
    for (int32_t e = 0; e <= 1650; ++e)
    {
        ASSERT_EQ(double_to_decimal::log10_pow2(e), ryu_ref_log10Pow2(e)) << e;
    }
    for (int32_t e = 0; e <= 2620; ++e)
    {
        ASSERT_EQ(double_to_decimal::log10_pow5(e), ryu_ref_log10Pow5(e)) << e;
    }
    for (int32_t e = 0; e <= 3528; ++e)
    {
        ASSERT_EQ(double_to_decimal::pow5_bits(e), ryu_ref_pow5bits(e)) << e;
    }

    // pow5_factor / multiple_of_pow5 / multiple_of_pow2: random values,
    // multiples of 5^k and of 2^k.
    cast_test::random rand(31);
    std::vector<uint64_t> values = { 1, 2, 4, 5, 10, 25, 125, UINT64_MAX };
    uint64_t pow5 = 1;
    for (int k = 0; k <= 27; ++k, pow5 *= 5)
    {
        values.push_back(pow5);
        values.push_back(pow5 * (1 + rand(UINT64_MAX / pow5)));
        values.push_back(pow5 + 1);
    }
    for (int k = 0; k < 64; ++k)
    {
        values.push_back((rand() | 1) << k);
    }
    for (int i = 0; i < 20000; ++i)
    {
        values.push_back(rand.bits() | 1);
        values.push_back(rand() | 1);
    }
    // upstream doesn't allow 0 (assert), eco returns 0.
    ASSERT_EQ(double_to_decimal::pow5_factor(0), 0u);
    for (uint64_t v : values)
    {
        ASSERT_EQ(double_to_decimal::pow5_factor(v), ryu_ref_pow5Factor(v)) << v;
        for (uint32_t p = 0; p < 64; ++p)
        {
            ASSERT_EQ(double_to_decimal::multiple_of_pow5(v, p),
                ryu_ref_multipleOfPowerOf5(v, p) != 0) << v << " p=" << p;
            ASSERT_EQ(double_to_decimal::multiple_of_pow2(v, p),
                ryu_ref_multipleOfPowerOf2(v, p) != 0) << v << " p=" << p;
        }
    }

    // mul_shift_64: every row of the tables.
    int rows = 0;
    ryu_ref_double_pow5_inv_split(&rows);
    for (int i = 0; i < rows; ++i)
    {
        const uint64_t* mul = double_to_decimal::pow5_inv_split()[i];
        for (int k = 0; k < 64; ++k)
        {
            const uint64_t m = rand() >> 9;     // 55 bits like 4 * m2 + 2
            const int32_t j = static_cast<int32_t>(64 + rand(120));
            ASSERT_EQ(double_to_decimal::mul_shift_64(m, mul, j),
                ryu_ref_mulShift64(m, mul, j)) << i;
        }
    }
    ryu_ref_double_pow5_split(&rows);
    for (int i = 0; i < rows; ++i)
    {
        const uint64_t* mul = double_to_decimal::pow5_split()[i];
        for (int k = 0; k < 64; ++k)
        {
            const uint64_t m = rand() >> 9;
            const int32_t j = static_cast<int32_t>(64 + rand(120));
            ASSERT_EQ(double_to_decimal::mul_shift_64(m, mul, j),
                ryu_ref_mulShift64(m, mul, j)) << i;
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// the helpers of float.
TEST_F(ryu_migration, helpers_float)
{
    // float_to_decimal has its own copies of the log helpers.
    for (int32_t e = 0; e <= 1650; ++e)
    {
        ASSERT_EQ(float_to_decimal::log10_pow2(e), ryu_ref_log10Pow2(e)) << e;
    }
    for (int32_t e = 0; e <= 2620; ++e)
    {
        ASSERT_EQ(float_to_decimal::log10_pow5(e), ryu_ref_log10Pow5(e)) << e;
    }
    for (int32_t e = 0; e <= 3528; ++e)
    {
        ASSERT_EQ(float_to_decimal::pow5_bits(e), ryu_ref_pow5bits(e)) << e;
    }

    cast_test::random rand(32);
    std::vector<uint32_t> values = { 1, 2, 4, 5, 10, 25, 125, UINT32_MAX };
    uint32_t pow5 = 1;
    for (int k = 0; k <= 13; ++k, pow5 *= 5)
    {
        values.push_back(pow5);
        values.push_back(pow5 * static_cast<uint32_t>(1 + rand(UINT32_MAX / pow5)));
        values.push_back(pow5 + 1);
    }
    for (int k = 0; k < 32; ++k)
    {
        values.push_back(static_cast<uint32_t>(rand() | 1) << k);
    }
    for (int i = 0; i < 20000; ++i)
    {
        values.push_back(static_cast<uint32_t>(rand.bits()) | 1);
    }
    // upstream doesn't allow 0 (assert), eco returns 0.
    ASSERT_EQ(float_to_decimal::pow5_factor_32(0), 0u);
    for (uint32_t v : values)
    {
        if (v == 0) { continue; }
        ASSERT_EQ(float_to_decimal::pow5_factor_32(v),
            ryu_ref_pow5factor_32(v)) << v;
        for (uint32_t p = 0; p < 32; ++p)
        {
            ASSERT_EQ(float_to_decimal::multiple_of_pow5_32(v, p),
                ryu_ref_multipleOfPowerOf5_32(v, p) != 0) << v << " p=" << p;
            ASSERT_EQ(float_to_decimal::multiple_of_pow2_32(v, p),
                ryu_ref_multipleOfPowerOf2_32(v, p) != 0) << v << " p=" << p;
        }
    }

    // mul_shift_32 and the two wrappers of it: every entry of the tables.
    // m has 27 bits (4 * m2 + 2), the result fits in 32 bits if shift >= 59.
    int size = 0;
    const uint64_t* inv = ryu_ref_float_pow5_inv_split(&size);
    for (int i = 0; i < size; ++i)
    {
        for (int k = 0; k < 64; ++k)
        {
            const uint32_t m = static_cast<uint32_t>(rand() >> 37);
            const int32_t j = static_cast<int32_t>(59 + rand(30));
            ASSERT_EQ(float_to_decimal::mul_shift_32(m, inv[i], j),
                ryu_ref_mulShift32(m, inv[i], j)) << i;
            ASSERT_EQ(float_to_decimal::mul_pow5_inv_div_pow2(
                m, static_cast<uint32_t>(i), j),
                ryu_ref_mulShift32(m, inv[i], j)) << i;
        }
    }
    const uint64_t* pow = ryu_ref_float_pow5_split(&size);
    for (int i = 0; i < size; ++i)
    {
        for (int k = 0; k < 64; ++k)
        {
            const uint32_t m = static_cast<uint32_t>(rand() >> 37);
            const int32_t j = static_cast<int32_t>(59 + rand(30));
            ASSERT_EQ(float_to_decimal::mul_shift_32(m, pow[i], j),
                ryu_ref_mulShift32(m, pow[i], j)) << i;
            ASSERT_EQ(float_to_decimal::mul_pow5_div_pow2(
                m, static_cast<uint32_t>(i), j),
                ryu_ref_mulShift32(m, pow[i], j)) << i;
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// core of double: every binary exponent with the mantissas of each path.
TEST_F(ryu_migration, d2d_structured)
{
    cast_test::random rand(33);
    mismatch bad;
    uint64_t count = 0;
    for (uint64_t exponent = 0; exponent < 0x7FF; ++exponent)
    {
        for (uint64_t mantissa : double_mantissas(rand))
        {
            check_d2d((exponent << 52) | mantissa, bad);
            ++count;
        }
    }
    EXPECT_GT(count, 200000u);
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// core and text of double: short decimals, integers and powers of ten.
TEST_F(ryu_migration, d2d_decimals)
{
    cast_test::random rand(34);
    mismatch bad;
    for (uint64_t i = 0; i < cast_test::scaled(200000); ++i)
    {
        const std::string text = short_decimal(rand, (i % 4 == 0) ? 320 : 30);
        const double value = strtod(text.c_str(), nullptr);
        check_d2d(cast_test::bits_of(value), bad);
        check_text((i % 2 == 0) ? value : -value, bad);
    }

    // integers: [1, 2^53) takes the fast path in cast(), d2d must give the
    // same decimal for them; larger integers have trailing zeros.
    for (uint64_t i = 0; i < cast_test::scaled(100000); ++i)
    {
        const double value = static_cast<double>(
            (i < 2000) ? i + 1 : rand.bits());
        check_d2d(cast_test::bits_of(value), bad);
        check_text(value, bad);
        check_text(value + 0.5, bad);
    }

    // powers of ten and of two, and their neighbours.
    for (int e = -330; e <= 310; ++e)
    {
        const double value =
            strtod(("1e" + std::to_string(e)).c_str(), nullptr);
        for (double v : { value, std::nextafter(value, 0.0),
            std::nextafter(value, INFINITY) })
        {
            check_d2d(cast_test::bits_of(v), bad);
            check_text(v, bad);
        }
    }
    for (int e = -1074; e <= 1023; ++e)
    {
        const double value = std::ldexp(1.0, e);
        for (double v : { value, std::nextafter(value, 0.0),
            std::nextafter(value, INFINITY), value * 3, value * 5 })
        {
            check_d2d(cast_test::bits_of(v), bad);
            check_text(v, bad);
        }
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// core and text of double: random bits.
TEST_F(ryu_migration, d2d_random)
{
    cast_test::random rand(35);
    mismatch bad;
    for (uint64_t i = 0; i < cast_test::scaled(1000000); ++i)
    {
        const uint64_t bits = rand();
        check_d2d(bits, bad);
        if (i % 4 == 0)
        {
            check_text(cast_test::double_of(bits), bad);
        }
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// core and text of float: every binary exponent with the mantissas of each
// path.
TEST_F(ryu_migration, f2d_structured)
{
    cast_test::random rand(36);
    mismatch bad;
    uint64_t count = 0;
    for (uint32_t exponent = 0; exponent < 0xFF; ++exponent)
    {
        for (uint32_t mantissa : float_mantissas(rand))
        {
            const uint32_t bits = (exponent << 23) | mantissa;
            check_f2d(bits, bad);
            check_text(cast_test::float_of(bits | (rand(2) << 31)), bad);
            ++count;
        }
    }
    EXPECT_GT(count, 20000u);
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// core and text of float: short decimals, integers and random bits.
TEST_F(ryu_migration, f2d_random)
{
    cast_test::random rand(37);
    mismatch bad;
    for (uint64_t i = 0; i < cast_test::scaled(200000); ++i)
    {
        const std::string text = short_decimal(rand, (i % 4 == 0) ? 46 : 12);
        const float value = strtof(text.c_str(), nullptr);
        check_f2d(cast_test::bits_of(value), bad);
        check_text((i % 2 == 0) ? value : -value, bad);
    }
    for (uint64_t i = 0; i < cast_test::scaled(100000); ++i)
    {
        const float value = static_cast<float>(
            (i < 2000) ? i + 1 : rand.bits());
        check_f2d(cast_test::bits_of(value), bad);
        check_text(value, bad);
        check_text(value + 0.5f, bad);
    }
    for (uint64_t i = 0; i < cast_test::scaled(1000000); ++i)
    {
        const uint32_t bits = static_cast<uint32_t>(rand());
        check_f2d(bits, bad);
        if (i % 4 == 0)
        {
            check_text(cast_test::float_of(bits), bad);
        }
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(ryu_migration, special_values)
{
    const double double_values[] = {
        0.0,
        -0.0,
        std::numeric_limits<double>::infinity(),
        -std::numeric_limits<double>::infinity(),
        std::numeric_limits<double>::quiet_NaN(),
        -std::numeric_limits<double>::quiet_NaN(),
        std::numeric_limits<double>::signaling_NaN(),
        std::numeric_limits<double>::denorm_min(),
        -std::numeric_limits<double>::denorm_min(),
        std::numeric_limits<double>::min(),
        std::numeric_limits<double>::max(),
        -std::numeric_limits<double>::max(),
        std::nextafter(std::numeric_limits<double>::min(), 0.0),
        1.0, -1.0, 0.1, 0.3, 1e23, 9007199254740992.0, 9007199254740993.0,
        5e-324, 1.7976931348623157e308, 2.2250738585072014e-308
    };
    mismatch bad;
    for (double value : double_values)
    {
        check_text(value, bad);
    }

    const float float_values[] = {
        0.0f,
        -0.0f,
        std::numeric_limits<float>::infinity(),
        -std::numeric_limits<float>::infinity(),
        std::numeric_limits<float>::quiet_NaN(),
        -std::numeric_limits<float>::quiet_NaN(),
        std::numeric_limits<float>::signaling_NaN(),
        std::numeric_limits<float>::denorm_min(),
        -std::numeric_limits<float>::denorm_min(),
        std::numeric_limits<float>::min(),
        std::numeric_limits<float>::max(),
        -std::numeric_limits<float>::max(),
        std::nextafter(std::numeric_limits<float>::min(), 0.0f),
        1.0f, -1.0f, 0.1f, 0.3f, 16777216.0f, 16777218.0f, 1e-45f,
        3.4028235e38f, 1.17549435e-38f
    };
    for (float value : float_values)
    {
        check_text(value, bad);
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();

    // examples of the upstream text.
    EXPECT_EQ(format(double_to_decimal::cast(0.0)), "0E0");
    EXPECT_EQ(format(double_to_decimal::cast(-0.0)), "-0E0");
    EXPECT_EQ(format(double_to_decimal::cast(1.0)), "1E0");
    EXPECT_EQ(format(double_to_decimal::cast(0.3)), "3E-1");
    EXPECT_EQ(format(double_to_decimal::cast(123456.0)), "1.23456E5");
    EXPECT_EQ(format(double_to_decimal::cast(5e-324)), "5E-324");
    EXPECT_EQ(format(double_to_decimal::cast(1.7976931348623157e308)),
        "1.7976931348623157E308");
    EXPECT_EQ(format(float_to_decimal::cast(0.3f)), "3E-1");
    EXPECT_EQ(format(float_to_decimal::cast(3.4028235e38f)), "3.4028235E38");
    EXPECT_EQ(format(float_to_decimal::cast(1e-45f)), "1E-45");
}


////////////////////////////////////////////////////////////////////////////////
// number_to_decimal: a double that is exactly a float takes the float path.
TEST_F(ryu_migration, unified_dispatch)
{
    EXPECT_TRUE(number_to_decimal::is_float_value(
        static_cast<double>(0.1f)));
    EXPECT_TRUE(number_to_decimal::is_float_value(1.5));
    EXPECT_TRUE(number_to_decimal::is_float_value(
        static_cast<double>(std::numeric_limits<float>::max())));
    EXPECT_TRUE(number_to_decimal::is_float_value(
        static_cast<double>(std::numeric_limits<float>::denorm_min())));
    EXPECT_TRUE(number_to_decimal::is_float_value(0.0));
    EXPECT_TRUE(number_to_decimal::is_float_value(-0.0));

    EXPECT_FALSE(number_to_decimal::is_float_value(0.1));
    EXPECT_FALSE(number_to_decimal::is_float_value(
        std::numeric_limits<double>::max()));
    EXPECT_FALSE(number_to_decimal::is_float_value(
        std::numeric_limits<double>::denorm_min()));

    // Float values widened to double must take the float path and match f2s.
    cast_test::random rand(38);
    uint64_t float_mismatches = 0;
    for (uint64_t i = 0; i < cast_test::scaled(200000); ++i)
    {
        const float value = cast_test::float_of(static_cast<uint32_t>(rand()));
        const double widened = static_cast<double>(value);
        const decimal actual = number_to_decimal::cast(widened);
        const decimal expected = float_to_decimal::cast(widened);
        if (actual.mantissa != expected.mantissa
            || actual.exponent != expected.exponent
            || actual.negative != expected.negative
            || actual.kind != expected.kind
            || format(actual) != upstream_f2s(value))
        {
            ++float_mismatches;
        }
    }
    EXPECT_EQ(0u, float_mismatches);

    // Doubles that are not exactly float values must take the double path.
    uint64_t double_mismatches = 0;
    for (uint64_t i = 0; i < cast_test::scaled(200000); ++i)
    {
        const double value = cast_test::double_of(rand());
        const bool is_float = number_to_decimal::is_float_value(value);
        const decimal actual = number_to_decimal::cast(value);
        const decimal expected = is_float
            ? float_to_decimal::cast(value)
            : double_to_decimal::cast(value);
        const std::string expected_string = is_float
            ? upstream_f2s(static_cast<float>(value))
            : upstream_d2s(value);
        if (actual.mantissa != expected.mantissa
            || actual.exponent != expected.exponent
            || actual.negative != expected.negative
            || actual.kind != expected.kind
            || format(actual) != expected_string)
        {
            ++double_mismatches;
        }
    }
    EXPECT_EQ(0u, double_mismatches);
}


////////////////////////////////////////////////////////////////////////////////
// core of float: all the values of float (about one minute of cpu time).
TEST_F(ryu_migration, DISABLED_f2d_exhaustive)
{
    const uint32_t threads = 8;
    std::vector<mismatch> bad(threads);
    std::vector<std::thread> pool;
    for (uint32_t t = 0; t < threads; ++t)
    {
        pool.emplace_back([t, threads, &bad]()
        {
            // positive floats only: the sign isn't an input of the core.
            const uint64_t span = (uint64_t{1} << 31) / threads;
            for (uint64_t bits = span * t; bits < span * (t + 1); ++bits)
            {
                check_f2d(static_cast<uint32_t>(bits), bad[t]);
            }
        });
    }
    for (std::thread& t : pool) { t.join(); }
    for (const mismatch& b : bad)
    {
        EXPECT_EQ(b.count, 0u) << b.details.str();
    }
}
