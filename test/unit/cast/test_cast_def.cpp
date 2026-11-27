/*******************************************************************************
@ name
    test_cast_def.cpp

@ function
    Test the shared parts of the cast: tables, result buffer and the SWAR
    digit parser (eco/cast/cast_def.hpp).

--------------------------------------------------------------------------------
@ [2026-11-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/cast/cast_integer.hpp>
#include <limits>
#include "cast_test.hpp"

using namespace eco::cast_detail;


////////////////////////////////////////////////////////////////////////////////
class cast_def : public ::testing::Test
{
public:
    // the reference of the digit parsers: one char at a time, at most
    // `limit` digits; return the count of the parsed chars.
    static size_t parse(
        const std::string& text, size_t limit, uint64_t& v)
    {
        size_t i = 0;
        for (; i < text.size() && i < limit; ++i)
        {
            if (text[i] < '0' || text[i] > '9') { break; }
            v = v * 10 + static_cast<uint64_t>(text[i] - '0');
        }
        return i;
    }

    // chars that are easily mistaken for a digit by the bit tricks: the
    // neighbours of '0' and '9', and the chars with the same low bits.
    static const std::vector<char>& noise()
    {
        static const std::vector<char> chars = {
            '/', ':', ';', '.', '-', '+', ' ', 'e', 'E', 'a', '@', '\0',
            '\x10', '\x19', '\x1f', '\x20', '\x29', '\x2f', '\x3a', '\x3f',
            '\x40', '\x49', '\x7f', '\x80', '\xaf', '\xb0', '\xb5', '\xb9',
            '\xba', '\xc6', '\xd0', '\xf0', '\xff' };
        return chars;
    }
};


////////////////////////////////////////////////////////////////////////////////
TEST_F(cast_def, tables)
{
    // CHAR_100: two digits of [0, 99].
    for (int i = 0; i < 100; ++i)
    {
        ASSERT_EQ(tables<>::CHAR_100[i * 2], '0' + i / 10);
        ASSERT_EQ(tables<>::CHAR_100[i * 2 + 1], '0' + i % 10);
    }

    // CHAR_256: two hex digits of a byte.
    const char* hex = "0123456789ABCDEF";
    for (int i = 0; i < 256; ++i)
    {
        ASSERT_EQ(tables<>::CHAR_256[i * 2], hex[i >> 4]);
        ASSERT_EQ(tables<>::CHAR_256[i * 2 + 1], hex[i & 15]);
    }

    // CHAR_UPPER/CHAR_LOWER: 36 digits and the prefix chars "BX".
    for (int i = 0; i < 36; ++i)
    {
        const char upper = static_cast<char>(i < 10 ? '0' + i : 'A' + i - 10);
        const char lower = static_cast<char>(i < 10 ? '0' + i : 'a' + i - 10);
        ASSERT_EQ(tables<>::CHAR_UPPER[i], upper);
        ASSERT_EQ(tables<>::CHAR_LOWER[i], lower);
    }
    ASSERT_STREQ(&tables<>::CHAR_UPPER[36], "BX");
    ASSERT_STREQ(&tables<>::CHAR_LOWER[36], "bx");

    // to_int: every char.
    for (int i = 0; i < 256; ++i)
    {
        const char c = static_cast<char>(i);
        int v = 36;
        if (c >= '0' && c <= '9') { v = c - '0'; }
        if (c >= 'a' && c <= 'z') { v = c - 'a' + 10; }
        if (c >= 'A' && c <= 'Z') { v = c - 'A' + 10; }
        ASSERT_EQ(tables<>::to_int(c), v) << i;
    }

    // overflow: the largest value that can be multiplied by the base.
    for (int base = 2; base <= 36; ++base)
    {
        ASSERT_EQ(overflow<uint64_t>::MAX[base - 1], UINT64_MAX / base);
        ASSERT_EQ(overflow<int64_t>::MAX[base - 1], INT64_MAX / base);
        ASSERT_EQ(overflow<int64_t>::MIN[base - 1], INT64_MIN / base);
        ASSERT_EQ(overflow<uint32_t>::MAX[base - 1], UINT32_MAX / base);
        ASSERT_EQ(overflow<int32_t>::MAX[base - 1], INT32_MAX / base);
        ASSERT_EQ(overflow<int32_t>::MIN[base - 1], INT32_MIN / base);
    }
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(cast_def, result)
{
    result r;
    ASSERT_EQ(r.size(), 0u);
    ASSERT_STREQ(r.c_str(), "");
    ASSERT_FALSE(r.fail());

    r.push_front("12345", 5);
    ASSERT_STREQ(r.c_str(), "12345");
    ASSERT_EQ(r.size(), 5u);
    r.edot();
    ASSERT_STREQ(r.c_str(), "1.2345");
    r.push_front('-');
    ASSERT_STREQ(r.c_str(), "-1.2345");
    ASSERT_EQ(r.size(), 7u);

    r.reset();
    r.push_front("12345", 5);
    r.fdot(3);
    ASSERT_STREQ(r.c_str(), "123.45");

    r.reset();
    r.push_front("00012", 5);
    r.remove_prefix_zero();
    ASSERT_STREQ(r.c_str(), "12");
    r.reset();
    r.push_front("000", 3);
    r.remove_prefix_zero();
    ASSERT_STREQ(r.c_str(), "0");

    r.fail(true);
    ASSERT_TRUE(r.fail());
    r.reset();
    ASSERT_FALSE(r.fail());
    ASSERT_EQ(r.size(), 0u);
}


////////////////////////////////////////////////////////////////////////////////
// load_4/load_8: the first char is the lowest byte on every machine.
TEST_F(cast_def, load)
{
    const char text[] = "\x01\x02\x03\x04\x05\x06\x07\x88";
    ASSERT_EQ(load_4(text), 0x04030201u);
    ASSERT_EQ(load_4(text + 4), 0x88070605u);
    ASSERT_EQ(load_8(text), 0x8807060504030201ull);
}


////////////////////////////////////////////////////////////////////////////////
// is_4_digits/is_8_digits: one char of every value in every position, the
// other chars are digits; and two bad chars together.
TEST_F(cast_def, is_digits)
{
    cast_test::random rand(1);
    for (int round = 0; round < 64; ++round)
    {
        const std::string digits = rand.digits(8);
        ASSERT_TRUE(is_8_digits(load_8(digits.c_str()))) << digits;
        ASSERT_TRUE(is_4_digits(load_4(digits.c_str()))) << digits;
        for (int pos = 0; pos < 8; ++pos)
        {
            for (int c = 0; c < 256; ++c)
            {
                std::string text = digits;
                text[pos] = static_cast<char>(c);
                const bool digit = (c >= '0' && c <= '9');
                ASSERT_EQ(is_8_digits(load_8(text.c_str())), digit)
                    << "pos=" << pos << " char=" << c;
                if (pos < 4)
                {
                    ASSERT_EQ(is_4_digits(load_4(text.c_str())), digit)
                        << "pos=" << pos << " char=" << c;
                }
            }
        }
    }

    // the carry of a bad char must not hide another bad char, or make a
    // digit look bad.
    for (char a : noise())
    {
        for (char b : noise())
        {
            for (int pos = 0; pos < 7; ++pos)
            {
                std::string text = "09090909";
                text[pos] = a;
                text[pos + 1] = b;
                ASSERT_FALSE(is_8_digits(load_8(text.c_str())));
                if (pos < 3)
                {
                    ASSERT_FALSE(is_4_digits(load_4(text.c_str())));
                }
            }
        }
    }
    ASSERT_TRUE(is_8_digits(load_8("00000000")));
    ASSERT_TRUE(is_8_digits(load_8("99999999")));
    ASSERT_TRUE(is_4_digits(load_4("0000")));
    ASSERT_TRUE(is_4_digits(load_4("9999")));
}

// is_4_digits: all the values of 4 chars.
TEST_F(cast_def, DISABLED_is_digits_exhaustive)
{
    uint64_t fails = 0;
    for (uint64_t x = 0; x <= UINT32_MAX; ++x)
    {
        bool digits = true;
        for (int i = 0; i < 4; ++i)
        {
            const uint32_t c = static_cast<uint32_t>(x >> (i * 8)) & 0xFF;
            digits = digits && (c >= '0' && c <= '9');
        }
        const uint32_t v = static_cast<uint32_t>(x);
        fails += (is_4_digits(v) != digits);
        // the same 4 chars in both halves of 8 chars, and in one half.
        fails += (is_8_digits((x << 32) | x) != digits);
        fails += (is_8_digits((x << 32) | 0x30303030u) != digits);
        fails += (is_8_digits((uint64_t{0x39393939u} << 32) | x) != digits);
    }
    ASSERT_EQ(fails, 0u);
}


////////////////////////////////////////////////////////////////////////////////
// to_4_digits: all the numbers; to_8_digits: edges and random numbers.
TEST_F(cast_def, to_digits)
{
    char text[16];
    for (uint32_t v = 0; v < 10000; ++v)
    {
        snprintf(text, sizeof(text), "%04u", v);
        ASSERT_EQ(to_4_digits(load_4(text)), v);
    }

    const uint32_t edges[] = { 0, 1, 9, 10, 99, 100, 9999, 10000, 12345678,
        87654321, 90000000, 9999999, 10000000, 99999998, 99999999 };
    for (uint32_t v : edges)
    {
        snprintf(text, sizeof(text), "%08u", v);
        ASSERT_EQ(to_8_digits(load_8(text)), v);
    }
    cast_test::random rand(2);
    for (uint64_t i = 0; i < cast_test::scaled(200000); ++i)
    {
        const uint32_t v = static_cast<uint32_t>(rand(100000000));
        snprintf(text, sizeof(text), "%08u", v);
        ASSERT_EQ(to_8_digits(load_8(text)), v);
    }
}

// to_8_digits: all the numbers of 8 digits.
TEST_F(cast_def, DISABLED_to_digits_exhaustive)
{
    // count the text up like an odometer, it is faster than snprintf.
    char text[9] = "00000000";
    uint64_t fails = 0;
    for (uint32_t v = 0; v < 100000000; ++v)
    {
        fails += (to_8_digits(load_8(text)) != v);
        for (int i = 7; i >= 0; --i)
        {
            if (text[i] != '9') { ++text[i]; break; }
            text[i] = '0';
        }
    }
    ASSERT_EQ(fails, 0u);
}


////////////////////////////////////////////////////////////////////////////////
// parse_digits_8/4/1 and parse_digits: every count of digits in [0, 40],
// the digits end at the end of the text or at a char that isn't a digit.
// The text has no '\0' behind it: no read behind the end.
TEST_F(cast_def, parse_digits)
{
    cast_test::random rand(3);
    std::vector<std::string> tails = { "" };
    for (char c : noise())
    {
        tails.push_back(std::string(1, c));
        tails.push_back(std::string(1, c) + "1234567890123");
    }

    for (size_t count = 0; count <= 40; ++count)
    {
        for (const std::string& tail : tails)
        {
            const std::string digits = rand.digits(count);
            const std::string full = digits + tail;
            const cast_test::exact_text text(full);
            const char* const c = text.data();
            const char* const e = c + text.size();
            const uint64_t init = rand(1000);

            // all the digits
            uint64_t want = init;
            uint64_t v = init;
            ASSERT_EQ(parse(full, full.size(), want), count);
            ASSERT_EQ(parse_digits(c, e, v) - c, static_cast<long>(count));
            ASSERT_EQ(v, want) << full;
            v = init;
            ASSERT_EQ(parse_digits_1(c, e, v) - c, static_cast<long>(count));
            ASSERT_EQ(v, want) << full;

            // blocks of 8 digits
            want = v = init;
            parse(full, count / 8 * 8, want);
            ASSERT_EQ(parse_digits_8(c, e, v) - c,
                static_cast<long>(count / 8 * 8));
            ASSERT_EQ(v, want) << full;

            // one block of 4 digits
            want = v = init;
            parse(full, count >= 4 ? 4 : 0, want);
            ASSERT_EQ(parse_digits_4(c, e, v) - c, count >= 4 ? 4 : 0);
            ASSERT_EQ(v, want) << full;

            // the range is shorter than the text: [c, c + size).
            for (size_t size = 0; size <= full.size() && size <= 20; ++size)
            {
                want = v = init;
                const size_t n = parse(full.substr(0, size), size, want);
                ASSERT_EQ(parse_digits(c, c + size, v) - c,
                    static_cast<long>(n));
                ASSERT_EQ(v, want) << full << " size=" << size;
            }
        }
    }
}
