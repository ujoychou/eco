/*******************************************************************************
@ name

@ function

@ exception

@ note

--------------------------------------------------------------------------------
@ [2025-06-26] ujoy created


--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <gtest/gtest.h>
#include <eco/type/number.hpp>
#include <cmath>
#include <cstdio>
#include <limits>


////////////////////////////////////////////////////////////////////////////////
class number : public ::testing::Test
{
public:
    static void SetUpTestSuite()
    {
    }
    static void TearDownTestSuite()
    {
    }

    // the reference of the bit functions: a loop of one bit.
    static uint32_t bits(uint64_t v)
    {
        uint32_t n = 0;
        for (; v != 0; v >>= 1) { ++n; }
        return n;
    }

    // the reference of decimal_digits: a loop of one digit.
    static uint32_t digits(uint64_t v)
    {
        uint32_t n = 1;
        for (; v >= 10; v /= 10) { ++n; }
        return n;
    }

    // every bit count [0, 64] with the values around the power of two, and
    // random low bits.
    template<typename check_t>
    static void each_bits(check_t check)
    {
        uint64_t state = 0x9E3779B97F4A7C15ull;
        check(0);
        check(UINT64_MAX);
        for (uint32_t i = 0; i < 64; i++)
        {
            const uint64_t p = (1ull << i);
            check(p - 1);
            check(p);
            check(p + 1);
            for (int k = 0; k < 16; k++)
            {
                state = state * 6364136223846793005ull + 1442695040888963407ull;
                check(p | (i == 0 ? 0 : state >> (64 - i)));
            }
        }
    }
};


////////////////////////////////////////////////////////////////////////////////
TEST_F(number, align)
{
    // log2ll: index of the highest bit, 0 isn't allowed.
    ASSERT_EQ(eco::log2ll(1), 0u);
    ASSERT_EQ(eco::log2ll(UINT64_MAX), 63u);
    for (uint64_t i = 1; i < 64; i++)
    {
        uint64_t v_min = (1ull << i);
        uint64_t v_max = (1ull << i) - 1;
        ASSERT_EQ(eco::log2ll(v_min), i);
        ASSERT_EQ(eco::log2ll(v_max), i - 1);
    }

    // clzll
    ASSERT_EQ(eco::clzll(0), 64u);
    ASSERT_EQ(eco::clzll(1), 63u);
    for (uint64_t i = 1; i < 64; i++)
    {
        uint64_t v_min = (1ull << i);
        uint64_t v_max = (1ull << i) - 1;
        ASSERT_EQ(eco::clzll(v_min), 63 - i);
        ASSERT_EQ(eco::clzll(v_max), 64 - i);
    }

    // chbll: count of the bits.
    ASSERT_EQ(eco::chbll(0), 0u);
    ASSERT_EQ(eco::chbll(1), 1u);
    for (uint64_t i = 1; i < 64; i++)
    {
        uint64_t v_min = (1ull << i);
        uint64_t v_max = (1ull << i) - 1;
        ASSERT_EQ(eco::chbll(v_min), i + 1);
        ASSERT_EQ(eco::chbll(v_max), i);
    }

    // power_of_two
    ASSERT_TRUE(eco::power_of_two(0));
    ASSERT_TRUE(eco::power_of_two(1));
    ASSERT_TRUE(eco::power_of_two(2));
    for (uint64_t i = 2; i < 64; i++)
    {
        uint64_t v_min = (1ull << i);
        uint64_t v_max = (1ull << i) - 1;
        ASSERT_TRUE(eco::power_of_two(v_min));
        ASSERT_FALSE(eco::power_of_two(v_max));
        ASSERT_FALSE(eco::power_of_two(v_min + 1));
    }
}


////////////////////////////////////////////////////////////////////////////////
// the bit functions give the same result as the loop of one bit.
TEST_F(number, bits)
{
    each_bits([](uint64_t v)
    {
        const uint32_t n = bits(v);
        ASSERT_EQ(eco::chbll(v), n) << v;
        ASSERT_EQ(eco::clzll(v), 64 - n) << v;
        if (v != 0)
        {
            ASSERT_EQ(eco::log2ll(v), n - 1) << v;
        }
    });
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(number, to_base_shift)
{
    for (uint32_t base = 0; base <= 1024; base++)
    {
        // base = 2^shift
        uint32_t shift = 0;
        for (uint32_t i = 1; i < 32; i++)
        {
            if (base == (1u << i)) { shift = i; }
        }
        ASSERT_EQ(eco::to_base_shift(base), shift) << base;
    }
    ASSERT_EQ(eco::to_base_shift(0x80000000u), 31u);
    ASSERT_EQ(eco::to_base_shift(0xFFFFFFFFu), 0u);
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(number, align_up)
{
    ASSERT_EQ(eco::align_up(0), 0u);
    ASSERT_EQ(eco::align_up(1), sizeof(void*));
    ASSERT_EQ(eco::align_up(sizeof(void*)), sizeof(void*));
    ASSERT_EQ(eco::align_up(sizeof(void*) + 1), 2 * sizeof(void*));
    for (size_t align = 1; align <= 4096; align *= 2)
    {
        for (size_t size = 0; size <= 3 * align; size++)
        {
            const size_t v = eco::align_up(size, align);
            ASSERT_EQ(v % align, 0u);
            ASSERT_GE(v, size);
            ASSERT_LT(v - size, align);
        }
    }

    // align_power_of_two: a power of two isn't changed, others are the next
    // power of two in [4, 256].
    ASSERT_EQ(eco::align_power_of_two(0), 0u);
    ASSERT_EQ(eco::align_power_of_two(1), 1u);
    ASSERT_EQ(eco::align_power_of_two(2), 2u);
    ASSERT_EQ(eco::align_power_of_two(3), 4u);
    ASSERT_EQ(eco::align_power_of_two(1024), 1024u);
    ASSERT_EQ(eco::align_power_of_two(1000), 256u);
    for (uint32_t v = 5; v < 256; v++)
    {
        uint32_t next = 4;
        for (; next < v; next *= 2) {}
        ASSERT_EQ(eco::align_power_of_two(v), next) << v;
    }

    // chbll_ge: bits of the power of two that is >= value.
    ASSERT_EQ(eco::chbll_ge(1), 1u);
    ASSERT_EQ(eco::chbll_ge(2), 2u);
    ASSERT_EQ(eco::chbll_ge(3), 3u);
    ASSERT_EQ(eco::chbll_ge(4), 3u);
    ASSERT_EQ(eco::chbll_ge(5), 4u);
    ASSERT_EQ(eco::chbll_ge(512), 10u);
    ASSERT_EQ(eco::chbll_ge(513), 11u);
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(number, decimal_digits)
{
    // pow10ll
    uint64_t pow10 = 1;
    for (uint32_t n = 0; n < 20; n++, pow10 *= 10)
    {
        ASSERT_EQ(eco::pow10ll(n), pow10);
    }

    // edges of the digit count: 10^n - 1, 10^n, 10^n + 1.
    ASSERT_EQ(eco::decimal_digits(uint32_t{0}), 1u);
    ASSERT_EQ(eco::decimal_digits(uint64_t{0}), 1u);
    ASSERT_EQ(eco::decimal_digits(UINT32_MAX), 10u);
    ASSERT_EQ(eco::decimal_digits(UINT64_MAX), 20u);
    for (uint32_t n = 1; n < 20; n++)
    {
        const uint64_t p = eco::pow10ll(n);
        ASSERT_EQ(eco::decimal_digits(p - 1), n);
        ASSERT_EQ(eco::decimal_digits(p), n + 1);
        ASSERT_EQ(eco::decimal_digits(p + 1), n + 1);
        if (p < UINT32_MAX)
        {
            ASSERT_EQ(eco::decimal_digits(static_cast<uint32_t>(p - 1)), n);
            ASSERT_EQ(eco::decimal_digits(static_cast<uint32_t>(p)), n + 1);
            ASSERT_EQ(eco::decimal_digits(static_cast<uint32_t>(p + 1)), n + 1);
        }
    }

    // every bit count: the guess of digits comes from the bit count.
    each_bits([](uint64_t v)
    {
        ASSERT_EQ(eco::decimal_digits(v), digits(v)) << v;
        const uint32_t w = static_cast<uint32_t>(v);
        ASSERT_EQ(eco::decimal_digits(w), digits(w)) << w;
    });

    // all the small values.
    for (uint32_t v = 0; v < 2000000; v++)
    {
        const uint32_t n = digits(v);
        ASSERT_EQ(eco::decimal_digits(v), n) << v;
        ASSERT_EQ(eco::decimal_digits(uint64_t{v}), n) << v;
    }
}

// all the values of uint32_t, it runs with --gtest_also_run_disabled_tests.
TEST_F(number, DISABLED_decimal_digits_exhaustive)
{
    uint32_t n = 1;
    uint64_t next = 10;
    uint64_t fails = 0;
    for (uint64_t v = 0; v <= UINT32_MAX; v++)
    {
        if (v == next) { ++n; next *= 10; }
        fails += (eco::decimal_digits(static_cast<uint32_t>(v)) != n);
        fails += (eco::decimal_digits(v) != n);
    }
    ASSERT_EQ(fails, 0u);
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(number, double_bits)
{
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const double values[] = {
        0.0, -0.0, 1.0, -1.0, 0.1, -123.456, inf, -inf, nan, -nan,
        std::numeric_limits<double>::min(), std::numeric_limits<double>::max(),
        std::numeric_limits<double>::denorm_min(),
        -std::numeric_limits<double>::denorm_min(),
        std::numeric_limits<double>::signaling_NaN() };
    for (double v : values)
    {
        ASSERT_EQ(eco::sign(v) != 0, std::signbit(v)) << v;
        ASSERT_EQ(eco::inf(v) != 0, std::isinf(v)) << v;
        ASSERT_EQ(eco::nan(v) != 0, std::isnan(v)) << v;
    }

    // bit_cast
    ASSERT_EQ(eco::bit_cast<uint64_t>(1.0), 0x3FF0000000000000ull);
    ASSERT_EQ(eco::bit_cast<uint32_t>(1.0f), 0x3F800000u);
    ASSERT_EQ(eco::bit_cast<double>(uint64_t{0xC000000000000000ull}), -2.0);

    // endian
    const uint32_t one = 1;
    const bool little = (*reinterpret_cast<const unsigned char*>(&one) == 1);
    ASSERT_EQ(eco::little_endian() != 0, little);
    ASSERT_EQ(eco::big_endian() != 0, !little);

    // signed_int
    ASSERT_TRUE(eco::signed_int<int32_t>());
    ASSERT_TRUE(eco::signed_int<int64_t>());
    ASSERT_FALSE(eco::signed_int<uint32_t>());
    ASSERT_FALSE(eco::signed_int<uint64_t>());
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(number, ieee_754)
{
    // -6.5 = -1.625 * 2^2
    eco::double_t d(-6.5);
    ASSERT_TRUE(d.sign());
    ASSERT_EQ(d.e, 1023 + 2);
    ASSERT_EQ(d.f, 0xA000000000000ull);
    ASSERT_FALSE(d.zero());
    ASSERT_FALSE(d.inf());
    ASSERT_FALSE(d.nan());
    d.normalize();
    ASSERT_EQ(d.f, 0x1A000000000000ull);
    ASSERT_EQ(d.e, 2 - 52);
    ASSERT_EQ(std::ldexp(static_cast<double>(d.f), d.e), 6.5);

    eco::float_t f(0.15625f);       // 1.25 * 2^-3
    ASSERT_FALSE(f.sign());
    ASSERT_EQ(f.e, 127 - 3);
    ASSERT_EQ(f.f, 0x200000u);
    f.normalize();
    ASSERT_EQ(std::ldexp(static_cast<double>(f.f), f.e), 0.15625);

    // subnormal
    eco::double_t s(std::numeric_limits<double>::denorm_min());
    ASSERT_EQ(s.e, 0);
    ASSERT_EQ(s.f, 1u);
    s.normalize();
    ASSERT_EQ(s.e, -1074);

    ASSERT_TRUE(eco::double_t(0.0).zero());
    ASSERT_TRUE(eco::double_t(-0.0).zero());
    ASSERT_TRUE(eco::double_t(-0.0).sign());
    ASSERT_TRUE(eco::double_t(std::numeric_limits<double>::infinity()).inf());
    ASSERT_TRUE(eco::double_t(std::numeric_limits<double>::quiet_NaN()).nan());
    ASSERT_TRUE(eco::float_t(std::numeric_limits<float>::infinity()).inf());
    ASSERT_TRUE(eco::float_t(std::numeric_limits<float>::quiet_NaN()).nan());
    ASSERT_FALSE(eco::float_t(1.0f).inf());

    // normal number: not zero, subnormal, infinity or nan.
    ASSERT_TRUE(eco::double_t(-1.0).normal());
    ASSERT_TRUE(eco::double_t(std::numeric_limits<double>::min()).normal());
    ASSERT_TRUE(eco::double_t(std::numeric_limits<double>::max()).normal());
    ASSERT_TRUE(eco::float_t(std::numeric_limits<float>::max()).normal());
    ASSERT_FALSE(eco::double_t(0.0).normal());
    ASSERT_FALSE(
        eco::double_t(std::numeric_limits<double>::denorm_min()).normal());
    ASSERT_FALSE(
        eco::double_t(std::numeric_limits<double>::infinity()).normal());
    ASSERT_FALSE(
        eco::float_t(std::numeric_limits<float>::quiet_NaN()).normal());

    // default is +0, and "f * 2^e".
    const eco::double_t zero;
    ASSERT_TRUE(zero.zero());
    ASSERT_FALSE(zero.sign());
    ASSERT_EQ(zero.f, 0u);
    const eco::double_t v(-3, 5);
    ASSERT_FALSE(v.sign());
    ASSERT_EQ(v.e, -3);
    ASSERT_EQ(v.f, 5u);
}
