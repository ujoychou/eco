/*******************************************************************************
@ name
    test_integer_to_string.cpp

@ function
    Test eco::integer_to_string (eco/cast/cast_integer.hpp).
    example    : limits, base.
    structured : decimal_digits (every digit count and bit count), kernel.
    oracle     : decimal_random (snprintf), base_random and format (a simple
                 model in this file, its digits are checked by std::to_chars).
    exhaustive : DISABLED_decimal_exhaustive (all the values of uint32_t).

--------------------------------------------------------------------------------
@ [2026-11-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/cast/cast_integer.hpp>
#include <charconv>
#include <cinttypes>
#include <limits>
#include <type_traits>
#include "cast_test.hpp"


////////////////////////////////////////////////////////////////////////////////
class integer_to_string : public ::testing::Test
{
public:
    struct format
    {
        int  base;
        int  width;
        char hold;
        bool positive;
        bool lower;
    };

    // eco: cast the integer to text.
    template<typename int_t>
    static std::string cast(int_t v, const format& f)
    {
        eco::cast_detail::result r;
        eco::integer_to_string conv;
        conv.format(static_cast<uint8_t>(f.base),
            static_cast<uint8_t>(f.width), f.hold);
        conv.positive(f.positive).lower(f.lower).cast(v, r);
        EXPECT_FALSE(r.fail());
        EXPECT_EQ(strlen(r.c_str()), r.size());
        return std::string(r.c_str(), r.size());
    }
    template<typename int_t>
    static std::string cast(int_t v)
    {
        return cast(v, format{ 10, 0, ' ', false, false });
    }

    // model: [hold][sign][prefix]digits, the digits come from a loop of one
    // digit, and they must be the same as the digits of std::to_chars.
    template<typename int_t>
    static std::string model(int_t v, const format& f)
    {
        const bool negative = std::is_signed<int_t>::value
            && static_cast<int64_t>(v) < 0;
        const uint64_t abs = negative
            ? 0 - static_cast<uint64_t>(static_cast<int64_t>(v))
            : static_cast<uint64_t>(v);

        const char* const chars = f.lower
            ? "0123456789abcdefghijklmnopqrstuvwxyz"
            : "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        std::string digits;
        uint64_t rest = abs;
        do
        {
            digits.insert(digits.begin(), chars[rest % f.base]);
            rest /= f.base;
        } while (rest > 0);

        char std_digits[65];
        const std::to_chars_result res = std::to_chars(
            std_digits, std_digits + sizeof(std_digits), abs, f.base);
        std::string std_text(std_digits, res.ptr);
        if (!f.lower)
        {
            for (char& c : std_text) { c = eco::to_upper(c); }
        }
        EXPECT_EQ(digits, std_text);

        std::string text;
        if (negative)        { text += '-'; }
        else if (f.positive) { text += '+'; }
        if (f.base == 16)    { text += f.lower ? "0x" : "0X"; }
        if (f.base == 2)     { text += f.lower ? "0b" : "0B"; }
        if (f.base == 8)     { text += '0'; }
        text += digits;

        // the width is limited to the longest text: 67 chars.
        const size_t width = (f.width < 67) ? f.width : 67;
        if (text.size() < width)
        {
            text.insert(0, width - text.size(), f.hold);
        }
        return text;
    }

    // libc: decimal text.
    static std::string libc(int32_t v)
    {
        char text[32];
        snprintf(text, sizeof(text), "%" PRId32, v);
        return text;
    }
    static std::string libc(uint32_t v)
    {
        char text[32];
        snprintf(text, sizeof(text), "%" PRIu32, v);
        return text;
    }
    static std::string libc(int64_t v)
    {
        char text[32];
        snprintf(text, sizeof(text), "%" PRId64, v);
        return text;
    }
    static std::string libc(uint64_t v)
    {
        char text[32];
        snprintf(text, sizeof(text), "%" PRIu64, v);
        return text;
    }

    // check the value as all the four types.
    template<typename check_t>
    static void each_type(uint64_t v, check_t check)
    {
        check(static_cast<int32_t>(v));
        check(static_cast<uint32_t>(v));
        check(static_cast<int64_t>(v));
        check(v);
    }

    // the edges: the values around 10^n and 2^n, positive and negative.
    static std::vector<uint64_t> edges()
    {
        std::vector<uint64_t> values = { 0 };
        uint64_t pow10 = 1;
        for (int n = 0; n < 20; ++n, pow10 *= 10)
        {
            for (uint64_t v : { pow10 - 1, pow10, pow10 + 1, pow10 * 9 })
            {
                values.push_back(v);
                values.push_back(0 - v);
            }
        }
        for (int n = 0; n < 64; ++n)
        {
            const uint64_t pow2 = uint64_t{1} << n;
            for (uint64_t v : { pow2 - 1, pow2, pow2 + 1 })
            {
                values.push_back(v);
                values.push_back(0 - v);
            }
        }
        return values;
    }
};


////////////////////////////////////////////////////////////////////////////////
TEST_F(integer_to_string, limits)
{
    eco::cast_detail::result r;
    eco::integer_to_string().cast(0, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "0");
    // int32_t
    eco::integer_to_string().cast(INT32_MAX, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "2147483647");
    eco::integer_to_string().cast(INT32_MIN, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "-2147483648");
    // uint32_t
    eco::integer_to_string().cast(UINT32_MAX, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "4294967295");
    // int64_t
    eco::integer_to_string().cast(INT64_MAX, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "9223372036854775807");
    eco::integer_to_string().cast(INT64_MIN, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "-9223372036854775808");
    // uint64_t
    eco::integer_to_string().cast(UINT64_MAX, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "18446744073709551615");

    // format: base + width + hold + positive
    eco::integer_to_string().format(10, 8, ' ').cast(-12345, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "  -12345");
    eco::integer_to_string().format(10, 8, '0').cast(12345, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "00012345");
    eco::integer_to_string().format(10, 8, '-').cast(12345, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "---12345");
    // format: upper
    eco::integer_to_string().format(16, 0, ' ').cast(0x123abc, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "0X123ABC");
    eco::integer_to_string().format(16, 10, ' ').lower(1).cast(0x123abc, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "  0x123abc");
    // format: setters
    eco::integer_to_string().base(8).width(6).hold('_').positive(1).cast(8, r);
    EXPECT_STREQ(r.c_str(), "__+010");
    EXPECT_EQ(r.size(), 6u);
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(integer_to_string, base)
{
    eco::cast_detail::result r;
    // base 16: all digits + min value
    eco::integer_to_string().format(16, 0, ' ').cast(0, r);
    EXPECT_STREQ(r.c_str(), "0X0");
    eco::integer_to_string().format(16, 0, ' ').cast(UINT64_MAX, r);
    EXPECT_STREQ(r.c_str(), "0XFFFFFFFFFFFFFFFF");
    eco::integer_to_string().format(16, 0, ' ').lower(1).cast(
        uint64_t(0x0123456789ABCDEFull), r);
    EXPECT_STREQ(r.c_str(), "0x123456789abcdef");
    eco::integer_to_string().format(16, 0, ' ').cast(INT32_MIN, r);
    EXPECT_STREQ(r.c_str(), "-0X80000000");
    eco::integer_to_string().format(16, 0, ' ').cast(INT64_MIN, r);
    EXPECT_STREQ(r.c_str(), "-0X8000000000000000");

    // base 2: the longest text, sign + "0B" + 64 digits
    eco::integer_to_string().format(2, 0, ' ').cast(5, r);
    EXPECT_STREQ(r.c_str(), "0B101");
    eco::integer_to_string().format(2, 0, ' ').cast(INT64_MIN, r);
    EXPECT_EQ(r.size(), 67u);
    EXPECT_STREQ(r.c_str(), "-0B1000000000000000"
        "000000000000000000000000000000000000000000000000");

    // base 8 / 36 / 7
    eco::integer_to_string().format(8, 0, ' ').cast(0, r);
    EXPECT_STREQ(r.c_str(), "00");
    eco::integer_to_string().format(8, 0, ' ').cast(-511, r);
    EXPECT_STREQ(r.c_str(), "-0777");
    eco::integer_to_string().format(36, 0, ' ').cast(UINT64_MAX, r);
    EXPECT_STREQ(r.c_str(), "3W5E11264SGSF");
    eco::integer_to_string().format(7, 0, ' ').lower(1).cast(INT64_MAX, r);
    EXPECT_STREQ(r.c_str(), "22341010611245052052300");

    // invalid base, then reuse the result
    eco::integer_to_string().format(37, 0, ' ').cast(1, r);
    EXPECT_TRUE(r.fail());
    EXPECT_EQ(r.size(), 0u);
    eco::integer_to_string().format(1, 0, ' ').cast(1, r);
    EXPECT_TRUE(r.fail());
    eco::integer_to_string().positive(1).cast(1, r);
    EXPECT_TRUE(!r.fail());
    EXPECT_STREQ(r.c_str(), "+1");

    // width: the text is 67 chars at most
    eco::integer_to_string().format(10, 30, '*').cast(-12345, r);
    EXPECT_STREQ(r.c_str(), "************************-12345");
    eco::integer_to_string().format(10, 255, '0').cast(UINT64_MAX, r);
    EXPECT_EQ(r.size(), 67u);
    EXPECT_STREQ(r.c_str(), "00000000000000000000000"
        "000000000000000000000000" "18446744073709551615");
}


////////////////////////////////////////////////////////////////////////////////
// invalid base: the result fails for every type, and it has no text.
TEST_F(integer_to_string, invalid_base)
{
    for (int base : { 0, 1, 37, 100, 255 })
    {
        each_type(123456789012345ull, [base](auto v)
        {
            eco::cast_detail::result r;
            eco::integer_to_string().format(
                static_cast<uint8_t>(base), 10, '0').cast(v, r);
            ASSERT_TRUE(r.fail()) << base;
            ASSERT_EQ(r.size(), 0u) << base;
            ASSERT_STREQ(r.c_str(), "");
        });
    }
}


////////////////////////////////////////////////////////////////////////////////
// decimal: every count of digits and every count of bits, as all the types.
TEST_F(integer_to_string, decimal_digits)
{
    for (uint64_t v : edges())
    {
        each_type(v, [](auto x)
        {
            ASSERT_EQ(cast(x), libc(x));
        });
    }
}


////////////////////////////////////////////////////////////////////////////////
// decimal: random numbers of all the sizes against snprintf.
TEST_F(integer_to_string, decimal_random)
{
    cast_test::random rand(11);
    for (uint64_t i = 0; i < cast_test::scaled(200000); ++i)
    {
        const uint64_t v = (rand(2) != 0) ? rand.bits() : 0 - rand.bits();
        each_type(v, [](auto x)
        {
            ASSERT_EQ(cast(x), libc(x));
        });
    }
}


////////////////////////////////////////////////////////////////////////////////
// all the bases in [2, 36]: edges and random numbers against the model.
TEST_F(integer_to_string, base_random)
{
    cast_test::random rand(12);
    std::vector<uint64_t> values = edges();
    for (uint64_t i = 0; i < cast_test::scaled(2000); ++i)
    {
        values.push_back(rand.bits());
        values.push_back(0 - rand.bits());
    }

    for (int base = 2; base <= 36; ++base)
    {
        for (int lower = 0; lower < 2; ++lower)
        {
            const format f = { base, 0, ' ', false, lower != 0 };
            for (uint64_t v : values)
            {
                each_type(v, [&f](auto x)
                {
                    ASSERT_EQ(cast(x, f), model(x, f)) << "base=" << f.base;
                });
            }
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// format: all the widths with hold, sign and prefix against the model.
TEST_F(integer_to_string, format)
{
    cast_test::random rand(13);
    const uint64_t values[] = { 0, 1, 7, 12345, 0 - uint64_t{12345},
        UINT32_MAX, UINT64_MAX, uint64_t{1} << 63, 99999999, 100000000 };
    const int bases[] = { 10, 16, 2, 8, 3, 36 };
    for (int width = 0; width <= 255; ++width)
    {
        for (char hold : { ' ', '0', '*' })
        {
            for (int base : bases)
            {
                const format f =
                    { base, width, hold, rand(2) != 0, rand(2) != 0 };
                for (uint64_t v : values)
                {
                    each_type(v, [&f](auto x)
                    {
                        ASSERT_EQ(cast(x, f), model(x, f))
                            << "base=" << f.base << " width=" << f.width;
                    });
                }
            }
        }
    }

    // random formats and numbers.
    for (uint64_t i = 0; i < cast_test::scaled(100000); ++i)
    {
        const format f = { static_cast<int>(2 + rand(35)),
            static_cast<int>(rand(4) == 0 ? rand(256) : rand(24)),
            static_cast<char>(' ' + rand(95)), rand(2) != 0, rand(2) != 0 };
        const uint64_t v = (rand(2) != 0) ? rand.bits() : 0 - rand.bits();
        each_type(v, [&f](auto x)
        {
            ASSERT_EQ(cast(x, f), model(x, f))
                << "base=" << f.base << " width=" << f.width;
        });
    }
}


////////////////////////////////////////////////////////////////////////////////
// decimal kernel: the digits are written as blocks of fixed width in front of
// "end", it may write 10 chars (uint32_t) or 20 chars (uint64_t) at most.
TEST_F(integer_to_string, kernel)
{
    typedef eco::integer_to_string_decimal dec;
    char buff[64];

    for (uint32_t v = 0; v < 100; ++v)
    {
        memset(buff, '#', sizeof(buff));
        dec::put_2(buff + 8, v);
        snprintf(buff + 32, 16, "%02u", v);
        ASSERT_EQ(memcmp(buff + 8, buff + 32, 2), 0);
        ASSERT_EQ(buff[7], '#');
        ASSERT_EQ(buff[10], '#');
    }
    for (uint32_t v = 0; v < 10000; ++v)
    {
        memset(buff, '#', sizeof(buff));
        dec::put_4(buff + 8, v);
        snprintf(buff + 32, 16, "%04u", v);
        ASSERT_EQ(memcmp(buff + 8, buff + 32, 4), 0);
        ASSERT_EQ(buff[7], '#');
        ASSERT_EQ(buff[12], '#');
    }

    cast_test::random rand(14);
    std::vector<uint64_t> values = edges();
    for (uint64_t i = 0; i < cast_test::scaled(100000); ++i)
    {
        values.push_back(rand.bits());
    }
    for (uint64_t v : values)
    {
        // put_8
        const uint32_t v8 = static_cast<uint32_t>(v % 100000000);
        memset(buff, '#', sizeof(buff));
        dec::put_8(buff + 8, v8);
        snprintf(buff + 32, 16, "%08u", v8);
        ASSERT_EQ(memcmp(buff + 8, buff + 32, 8), 0);
        ASSERT_EQ(buff[7], '#');
        ASSERT_EQ(buff[16], '#');

        // put: uint64_t
        char* const end = buff + 40;
        memset(buff, '#', sizeof(buff));
        std::string want = libc(v);
        uint32_t n = dec::put(end, v);
        ASSERT_EQ(std::string(end - n, n), want);
        ASSERT_EQ(end[-21], '#');
        ASSERT_EQ(end[0], '#');

        // put: uint32_t
        const uint32_t v32 = static_cast<uint32_t>(v);
        memset(buff, '#', sizeof(buff));
        want = libc(v32);
        n = dec::put(end, v32);
        ASSERT_EQ(std::string(end - n, n), want);
        ASSERT_EQ(end[-11], '#');
        ASSERT_EQ(end[0], '#');
    }
}


////////////////////////////////////////////////////////////////////////////////
// decimal: all the values of uint32_t, as uint32_t and int32_t.
TEST_F(integer_to_string, DISABLED_decimal_exhaustive)
{
    // count the text up like an odometer, it is faster than snprintf.
    char text[11] = "0000000000";
    uint32_t begin = 9;         // the first digit of the number in the text
    uint64_t fails = 0;
    eco::cast_detail::result r;
    eco::integer_to_string conv;
    for (uint64_t v = 0; v <= UINT32_MAX; ++v)
    {
        const uint32_t size = 10 - begin;
        conv.cast(static_cast<uint32_t>(v), r);
        fails += (r.size() != size
            || memcmp(r.c_str(), text + begin, size + 1) != 0);
        if (v <= INT32_MAX)
        {
            conv.cast(static_cast<int32_t>(v), r);
            fails += (r.size() != size
                || memcmp(r.c_str(), text + begin, size + 1) != 0);
            conv.cast(-static_cast<int32_t>(v), r);
            const uint32_t sign = (v != 0);
            fails += (r.size() != size + sign
                || memcmp(r.c_str() + sign, text + begin, size + 1) != 0
                || (sign != 0 && r.c_str()[0] != '-'));
        }

        // text + 1
        int i = 9;
        for (; text[i] == '9'; --i) { text[i] = '0'; }
        ++text[i];
        if (static_cast<uint32_t>(i) < begin) { begin = i; }
    }
    ASSERT_EQ(fails, 0u);
}
