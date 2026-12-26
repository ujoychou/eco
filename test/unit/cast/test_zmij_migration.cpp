/*******************************************************************************
@ name
    test_zmij_migration.cpp

@ function
    eco/cast/cast_double_zmij.hpp is migrated from vitaut/zmij (zmij.cc). This
    file finds the errors of the migration: the unmodified upstream code in
    test/3rd/zmij is the oracle.
    table      : the shared powers of 5 against compute_pow10 of upstream.
    core       : the decimal of double / float against to_decimal of upstream,
                 on structured values (every binary exponent), short decimals
                 and random values.
    ryu        : both kernels give a decimal of the same length.
    exhaustive : DISABLED_float_exhaustive (all the values of float).

@ note
    The mantissa and the exponent are compared as they are, with the trailing
    zeros: eco must take the same path as upstream.

--------------------------------------------------------------------------------
@ [2026-12-25] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/cast/cast_double_ryu.hpp>
#include <eco/cast/cast_double_zmij.hpp>
#include <cmath>
#include <limits>
#include <thread>
#include "cast_test.hpp"
#include "zmij/zmij.h"

using eco::cast_detail::decimal;
using eco::cast_detail::decimal_kind;


////////////////////////////////////////////////////////////////////////////////
class zmij_migration : public ::testing::Test
{
public:
    typedef cast_test::mismatch mismatch;

    template<typename float_t>
    static void check(float_t value, mismatch& bad)
    {
        if (!std::isfinite(value)) { return; }
        const auto want = zmij::detail::to_decimal(value);
        const decimal d =
            eco::zmij_detail::float_to_decimal<float_t>::cast(value);
        if (d.mantissa != static_cast<uint64_t>(want.sig)
            || d.exponent != want.exp || d.negative != want.negative
            || d.kind != (value == 0
                ? decimal_kind::zero : decimal_kind::finite))
        {
            bad.add() << "bits=" << std::hex << cast_test::bits_of(value)
                << std::dec << " eco=" << d.mantissa << "E" << d.exponent
                << " ref=" << want.sig << "E" << want.exp;
        }
    }

    // the count of digits without the trailing zeros.
    static size_t length(const decimal& d)
    {
        return std::to_string(d.mantissa).find_last_not_of('0') + 1;
    }

    static double to_double(const decimal& d)
    {
        const std::string text = std::to_string(d.mantissa)
            + "e" + std::to_string(d.exponent);
        return strtod(text.c_str(), nullptr);
    }
};


////////////////////////////////////////////////////////////////////////////////
TEST_F(zmij_migration, table)
{
    typedef eco::cast_detail::pow5_table<> table_t;
    for (int q = -307; q <= table_t::max; ++q)      // the range of upstream
    {
        const auto want = zmij::detail::compute_pow10(q);
        ASSERT_EQ(table_t::get(q)[0], want.hi) << q;
        ASSERT_EQ(table_t::get(q)[1], want.lo) << q;
    }
}


////////////////////////////////////////////////////////////////////////////////
// every binary exponent: the power of two (the irregular interval), its
// neighbours, exact binary fractions and random mantissas.
TEST_F(zmij_migration, structured)
{
    cast_test::random rand(71);
    mismatch bad;
    for (uint64_t e = 0; e < 0x7FF; ++e)
    {
        const uint64_t mask = (uint64_t{1} << 52) - 1;
        for (uint64_t m : { uint64_t{0}, uint64_t{1}, uint64_t{2},
            mask, mask - 1, mask / 2, mask / 2 + 1 })
        {
            check(cast_test::double_of((e << 52) | m), bad);
        }
        for (int zeros = 0; zeros < 52; ++zeros)
        {
            check(cast_test::double_of(
                (e << 52) | ((rand() << zeros) & mask)), bad);
        }
    }
    for (uint32_t e = 0; e < 0xFF; ++e)
    {
        const uint32_t mask = (1u << 23) - 1;
        for (uint32_t m : { 0u, 1u, 2u, mask, mask - 1, mask / 2, mask / 2 + 1 })
        {
            check(cast_test::float_of((e << 23) | m), bad);
        }
        for (int zeros = 0; zeros < 23; ++zeros)
        {
            check(cast_test::float_of((e << 23)
                | (static_cast<uint32_t>(rand() << zeros) & mask)), bad);
        }
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// short decimals, integers with fractions (ties of the last digit: x.25,
// x.75) and random bits.
TEST_F(zmij_migration, random)
{
    cast_test::random rand(72);
    mismatch bad;
    for (uint64_t i = 0; i < cast_test::scaled(300000); ++i)
    {
        const int range = (i % 4 == 0) ? 320 : 20;
        const std::string text = "1" + rand.digits(rand(17)) + "e"
            + std::to_string(static_cast<int>(rand(2 * range + 1)) - range);
        check(strtod(text.c_str(), nullptr), bad);
        check(strtof(text.c_str(), nullptr), bad);

        const double fraction = static_cast<double>(rand(1024)) / 1024;
        check(static_cast<double>(rand.bits()) + fraction, bad);
        check(static_cast<float>(rand.bits()) / 8, bad);
        check(static_cast<double>(rand.bits()) / 4, bad);
    }
    for (uint64_t i = 0; i < cast_test::scaled(2000000); ++i)
    {
        check(cast_test::double_of(rand()), bad);
        check(cast_test::float_of(static_cast<uint32_t>(rand())), bad);
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(zmij_migration, special_values)
{
    typedef eco::zmij_detail::float_to_decimal<double> d_t;
    typedef eco::zmij_detail::float_to_decimal<float> f_t;
    const double inf = std::numeric_limits<double>::infinity();
    const double nan = std::numeric_limits<double>::quiet_NaN();
    const float  inf_f = std::numeric_limits<float>::infinity();
    const float  nan_f = std::numeric_limits<float>::quiet_NaN();
    EXPECT_EQ(d_t::cast(inf).kind, decimal_kind::infinity);
    EXPECT_EQ(d_t::cast(-inf).kind, decimal_kind::infinity);
    EXPECT_TRUE(d_t::cast(-inf).negative);
    EXPECT_EQ(d_t::cast(nan).kind, decimal_kind::nan);
    EXPECT_EQ(f_t::cast(inf_f).kind, decimal_kind::infinity);
    EXPECT_EQ(f_t::cast(nan_f).kind, decimal_kind::nan);
    EXPECT_EQ(d_t::cast(0.0).kind, decimal_kind::zero);
    EXPECT_EQ(d_t::cast(-0.0).kind, decimal_kind::zero);
    EXPECT_TRUE(d_t::cast(-0.0).negative);
    EXPECT_EQ(f_t::cast(-0.0f).kind, decimal_kind::zero);

    mismatch bad;
    for (double v : { 0.0, -0.0, 1.0, -1.0, 0.1, 0.3, 1e23, 5e-324,
        9007199254740993.0, 1.7976931348623157e308, 2.2250738585072014e-308 })
    {
        check(v, bad);
        check(static_cast<float>(v), bad);
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}


////////////////////////////////////////////////////////////////////////////////
// zmij against ryu: the same count of digits, and both are rounded back.
TEST_F(zmij_migration, against_ryu)
{
    cast_test::random rand(73);
    mismatch bad;
    uint64_t different = 0;
    for (uint64_t i = 0; i < cast_test::scaled(300000); ++i)
    {
        const double v = (i % 2 == 0)
            ? std::fabs(cast_test::double_of(rand()))
            : std::ldexp(1.0, static_cast<int>(rand(2098)) - 1074);
        if (!std::isfinite(v) || v == 0) { continue; }
        const decimal z = eco::zmij_detail::float_to_decimal<double>::cast(v);
        const decimal r = eco::ryu_detail::double_to_decimal::cast(v);
        different += (std::to_string(z.mantissa).substr(0, length(z))
            != std::to_string(r.mantissa).substr(0, length(r)));
        if (length(z) != length(r) || to_double(z) != v || to_double(r) != v)
        {
            bad.add() << "bits=" << std::hex << cast_test::bits_of(v)
                << std::dec << " zmij=" << z.mantissa << "E" << z.exponent
                << " ryu=" << r.mantissa << "E" << r.exponent;
        }
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
    printf("[ INFO ] zmij and ryu choose different digits: %llu\n",
        static_cast<unsigned long long>(different));
}


////////////////////////////////////////////////////////////////////////////////
// all the positive values of float.
TEST_F(zmij_migration, DISABLED_float_exhaustive)
{
    const uint32_t threads = 8;
    std::vector<mismatch> bad(threads);
    std::vector<std::thread> pool;
    for (uint32_t t = 0; t < threads; ++t)
    {
        pool.emplace_back([t, threads, &bad]()
        {
            const uint64_t span = (uint64_t{1} << 31) / threads;
            for (uint64_t bits = span * t; bits < span * (t + 1); ++bits)
            {
                check(cast_test::float_of(static_cast<uint32_t>(bits)), bad[t]);
            }
        });
    }
    for (std::thread& t : pool) { t.join(); }
    for (const mismatch& b : bad)
    {
        EXPECT_EQ(b.count, 0u) << b.details.str();
    }
}
