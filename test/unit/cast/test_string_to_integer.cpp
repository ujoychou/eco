/*******************************************************************************
@ name
    test_string_to_integer.cpp

@ function
    Test eco::string_to_integer (eco/cast/cast_integer.hpp).
    example    : error, split, normal, base_prefix, error_message.
    structured : limits (max/min of every type in every base), long_digits.
    oracle     : random (a simple model in this file + strtoll/strtoull),
                 round_trip (eco::integer_to_string).
    All the random texts have no '\0' behind them.

--------------------------------------------------------------------------------
@ [2026-11-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/cast/cast_integer.hpp>
#include <cerrno>
#include <limits>
#include <type_traits>
#include "cast_test.hpp"


////////////////////////////////////////////////////////////////////////////////
class string_to_integer : public ::testing::Test
{
public:
    inline void error_1()
    {
        eco::string_to_integer<int> a("");
        ASSERT_EQ(a.value, 0);
        ASSERT_EQ(a.error, -1);
        ASSERT_EQ(a.end, nullptr);
        ASSERT_FALSE(a.cast("-"));
        ASSERT_EQ(a.value, 0);
        ASSERT_EQ(a.error, -1);
        ASSERT_EQ(a.end, nullptr);
    }

    inline void error_2()
    {
        eco::string_to_integer<uint32_t> a("-1");
        ASSERT_EQ(a.value, 0u);
        ASSERT_EQ(a.error, -2);
        ASSERT_EQ(a.end, nullptr);
        eco::string_to_integer<uint64_t> b("-1");
        ASSERT_EQ(b.value, 0u);
        ASSERT_EQ(b.error, -2);
        ASSERT_EQ(a.end, nullptr);
    }

    inline void error_3()
    {
        eco::string_to_integer<int> a("a", 1);
        ASSERT_EQ(a.value, 0);
        ASSERT_EQ(a.error, -3);
        ASSERT_EQ(a.end, nullptr);
        ASSERT_FALSE(a.cast("123", 37));
        ASSERT_EQ(a.value, 0);
        ASSERT_EQ(a.error, -3);
        ASSERT_EQ(a.end, nullptr);
    }

    template<typename int_t>
    inline void error_4(const char* c, int base, int_t v, const char* end)
    {
        eco::string_to_integer<int_t> a(c, base);
        ASSERT_EQ(a.error, -4);
        ASSERT_EQ(a.value, v);
        ASSERT_EQ(a.end, end);
    }

    inline eco::bool_t signed_string(const char* c)
    {
        for (; *c && eco::empty(*c); ++c) {}
        return (*c == '-');
    }

    template<typename int_t>
    inline void error_5(const char* c, int base)
    {
        eco::string_to_integer<int_t> a(c, base);
        ASSERT_EQ(a.error, -5);
        if (signed_string(c))
        {
            ASSERT_EQ(a.value, std::numeric_limits<int_t>::min());
        }
        else
        {
            ASSERT_EQ(a.value, std::numeric_limits<int_t>::max());
        }
        ASSERT_EQ(a.end, nullptr);
    }

public:
    inline std::vector<int> split(const char* input, int base)
    {
        std::vector<int> result;
        eco::string_to_integer<int> a(input, base);
        if (a.end != input)
        {
            result.push_back(a.value);
        }
        while (a.end != nullptr)
        {
            a.end = a.next(a.end, base);
            if (a.end != NULL)
            {
                a.cast(a.end, base);
                result.push_back(a.value);
            }
        }
        return result;
    }

    inline void zero(int base)
    {
        eco::string_to_integer<int> a("+0", base);
        ASSERT_EQ(a.value, 0);
        ASSERT_EQ(a.error, 0);
        ASSERT_EQ(a.end, nullptr);
        ASSERT_TRUE(a.cast("-0", base));
        ASSERT_EQ(a.value, 0);
        ASSERT_EQ(a.error, 0);
        ASSERT_EQ(a.end, nullptr);
        ASSERT_TRUE(a.cast("0", base));
        ASSERT_EQ(a.value, 0);
        ASSERT_EQ(a.error, 0);
        ASSERT_EQ(a.end, nullptr);
    }

    template<typename int_t>
    inline void value(int base, const char* c, int_t v)
    {
        eco::string_to_integer<int_t> a(c, base);
        ASSERT_EQ(a.value, v);
        ASSERT_EQ(a.error, 0);
        ASSERT_EQ(a.end, nullptr);
    }

public:
    // the result of a cast: "value" is extended to 64 bits, "end" is the
    // offset of the invalid char, -1 if there is none.
    struct outcome
    {
        int      error;
        uint64_t value;
        long     end;

        inline bool operator==(const outcome& o) const
        {
            return error == o.error && value == o.value && end == o.end;
        }
    };
    friend std::ostream& operator<<(std::ostream& os, const outcome& o)
    {
        return os << "{error=" << o.error << " value="
            << static_cast<int64_t>(o.value) << " end=" << o.end << "}";
    }

    // eco: the text is in a heap block of the exact size, the constructor
    // and cast() of a used object must give the same result.
    template<typename int_t>
    static outcome cast(const std::string& text, int base)
    {
        const cast_test::exact_text exact(text);
        const eco::string_to_integer<int_t> a(exact.view(), base);
        const outcome result = {
            a.error, static_cast<uint64_t>(a.value), exact.offset(a.end) };

        eco::string_to_integer<int_t> b("77x", 10);
        EXPECT_EQ(b.cast(exact.view(), base), a.error == 0);
        // the errors in front of the number don't set the value.
        const int_t value = (a.error == -2 || a.error == -3) ? 0 : a.value;
        EXPECT_EQ(b.error, a.error) << text;
        EXPECT_EQ(b.value, value) << text;
        EXPECT_EQ(b.end, a.end) << text;
        return result;
    }

    static uint32_t digit(char c)
    {
        if (c >= '0' && c <= '9') { return static_cast<uint32_t>(c - '0'); }
        if (c >= 'a' && c <= 'z') { return static_cast<uint32_t>(c - 'a' + 10); }
        if (c >= 'A' && c <= 'Z') { return static_cast<uint32_t>(c - 'A' + 10); }
        return 36;
    }

    // model: [space][+|-][0x|0b]digits, one char at a time, the number is
    // accumulated in 128 bits and compared with the limit of the type.
    template<typename int_t>
    static outcome model(const std::string& text, int base)
    {
        typedef unsigned __int128 uint128_t;
        size_t c = 0;
        const size_t e = text.size();
        for (; c < e && (text[c] == ' ' || text[c] == '\t'
            || text[c] == '\r' || text[c] == '\n'); ++c) {}
        if (c >= e) { return { -1, 0, -1 }; }

        const bool negative = (text[c] == '-');
        if (negative || text[c] == '+') { ++c; }
        if (c >= e) { return { -1, 0, -1 }; }
        if (negative && !std::is_signed<int_t>::value) { return { -2, 0, -1 }; }

        if (base == 0)
        {
            base = 10;
            if (text[c] == '0')
            {
                base = 8;
                const char p = (c + 2 < e) ? eco::to_upper(text[c + 1]) : 0;
                if (p == 'X' && digit(text[c + 2]) < 16) { base = 16; c += 2; }
                if (p == 'B' && digit(text[c + 2]) < 2)  { base = 2;  c += 2; }
            }
        }
        else if (base < 2 || base > 36)
        {
            return { -3, 0, -1 };
        }

        const uint128_t limit = static_cast<uint128_t>(
            std::numeric_limits<int_t>::max()) + (negative ? 1 : 0);
        uint128_t v = 0;
        for (; c < e && digit(text[c]) < static_cast<uint32_t>(base); ++c)
        {
            // it stays over the limit once it is over.
            if (v <= limit) { v = v * base + digit(text[c]); }
        }
        if (v > limit)
        {
            const int_t value = negative ? std::numeric_limits<int_t>::min()
                : std::numeric_limits<int_t>::max();
            return { -5, static_cast<uint64_t>(value), -1 };
        }
        const uint64_t abs = static_cast<uint64_t>(v);
        const int_t value = static_cast<int_t>(negative ? 0 - abs : abs);
        if (c < e)
        {
            return { -4, static_cast<uint64_t>(value), static_cast<long>(c) };
        }
        return { 0, static_cast<uint64_t>(value), -1 };
    }

    // the digits of v in the base.
    static std::string digits(unsigned __int128 v, int base, bool lower = false)
    {
        const char* const chars = lower
            ? "0123456789abcdefghijklmnopqrstuvwxyz"
            : "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZ";
        std::string text;
        do
        {
            text.insert(text.begin(), chars[static_cast<int>(v % base)]);
            v /= base;
        } while (v > 0);
        return text;
    }

    // check a text as all the four types against the model.
    static void check(const std::string& text, int base)
    {
        ASSERT_EQ(cast<int32_t>(text, base), model<int32_t>(text, base))
            << "int32_t '" << text << "' base=" << base;
        ASSERT_EQ(cast<uint32_t>(text, base), model<uint32_t>(text, base))
            << "uint32_t '" << text << "' base=" << base;
        ASSERT_EQ(cast<int64_t>(text, base), model<int64_t>(text, base))
            << "int64_t '" << text << "' base=" << base;
        ASSERT_EQ(cast<uint64_t>(text, base), model<uint64_t>(text, base))
            << "uint64_t '" << text << "' base=" << base;
    }

    // max and min of the type in every base: the limit is cast, one more is
    // an overflow.
    template<typename int_t>
    static void limits()
    {
        typedef unsigned __int128 uint128_t;
        const int_t max = std::numeric_limits<int_t>::max();
        const int_t min = std::numeric_limits<int_t>::min();
        const uint128_t max_abs = static_cast<uint128_t>(max);
        const uint128_t min_abs = std::is_signed<int_t>::value ? max_abs + 1 : 0;
        for (int base = 2; base <= 36; ++base)
        {
            for (const char* zeros : { "", "0", "000000000000000000000000",
                "00000000000000000000000000000000000000000000000000000000000000000" })
            {
                // max
                std::string text = zeros + digits(max_abs, base);
                ASSERT_EQ(cast<int_t>(text, base),
                    (outcome{ 0, static_cast<uint64_t>(max), -1 })) << text;
                text = zeros + digits(max_abs + 1, base);
                ASSERT_EQ(cast<int_t>(text, base),
                    (outcome{ -5, static_cast<uint64_t>(max), -1 })) << text;
                text = zeros + digits(max_abs * base, base, true) + "z";
                ASSERT_EQ(cast<int_t>(text, base),
                    (outcome{ -5, static_cast<uint64_t>(max), -1 })) << text;
                text = "+" + (zeros + digits(max_abs - 1, base, true));
                ASSERT_EQ(cast<int_t>(text, base),
                    (outcome{ 0, static_cast<uint64_t>(max - 1), -1 })) << text;
                // the limit in front of an invalid char.
                text = zeros + digits(max_abs, base) + "!";
                ASSERT_EQ(cast<int_t>(text, base), (outcome{ -4,
                    static_cast<uint64_t>(max), long(text.size() - 1) })) << text;

                // min
                if (std::is_signed<int_t>::value)
                {
                    text = "-" + (zeros + digits(min_abs, base));
                    ASSERT_EQ(cast<int_t>(text, base),
                        (outcome{ 0, static_cast<uint64_t>(min), -1 })) << text;
                    text = "-" + (zeros + digits(min_abs + 1, base));
                    ASSERT_EQ(cast<int_t>(text, base),
                        (outcome{ -5, static_cast<uint64_t>(min), -1 })) << text;
                    text = "-" + (zeros + digits(min_abs - 1, base));
                    ASSERT_EQ(cast<int_t>(text, base),
                        (outcome{ 0, static_cast<uint64_t>(min + 1), -1 })) << text;
                }
            }
        }
    }

    // integer -> text -> integer, in all the bases. The text of base 2/8/16
    // has a prefix, it is cast back by base 0.
    template<typename int_t>
    static void round_trip(int_t v, cast_test::random& rand)
    {
        eco::cast_detail::result r;
        eco::string_to_integer<int_t> a("");
        for (int base = 2; base <= 36; ++base)
        {
            const bool prefix = (base == 2 || base == 8 || base == 16);
            eco::integer_to_string conv;
            conv.format(static_cast<uint8_t>(base),
                static_cast<uint8_t>(rand(30)), ' ');
            conv.lower(rand(2) != 0).positive(rand(2) != 0).cast(v, r);
            ASSERT_TRUE(a.cast(eco::string_view(r.c_str(), r.size()),
                prefix ? 0 : base)) << r.c_str() << " base=" << base;
            ASSERT_EQ(a.value, v) << r.c_str() << " base=" << base;
            ASSERT_EQ(a.end, nullptr);
        }
        // base 10 is also detected by base 0.
        eco::integer_to_string().cast(v, r);
        ASSERT_TRUE(a.cast(eco::string_view(r.c_str(), r.size()), 0));
        ASSERT_EQ(a.value, v) << r.c_str();
    }
};


////////////////////////////////////////////////////////////////////////////////
TEST_F(string_to_integer, error)
{
    this->error_1();
    this->error_2();
    this->error_3();

    // base = 10
    const char* c = "abc";
    this->error_4<int>(c, 10, 0, c);
    c = "  00123456789  ";
    this->error_4<int>(c, 10, 123456789, c + 13);
    c = "  -00123456789  ";
    this->error_4<int>(c, 10, -123456789, c + 14);
    // base = 2
    c = "  0012345";
    this->error_4<int>(c, 2, 1, c + 5);
    c = "  -0012345";
    this->error_4<int>(c, 2, -1, c + 6);
    // base = 8
    c = "  0012345678";
    this->error_4<int>(c, 8, 01234567, c + 11);
    c = "  -0012345678";
    this->error_4<int>(c, 8, -01234567, c + 12);
    // base = 16
    c = "  00123456789abcdefg";
    this->error_4<int64_t>(c, 16, 0x123456789abcdefull, c + 19);
    c = "  -00123456789abcdefg";
    this->error_4<int64_t>(c, 16, -0x123456789abcdefull, c + 20);

    // base = 10
    this->error_5<int32_t> ("2147483648", 10);
    this->error_5<uint32_t>("4294967296", 10);
    this->error_5<int64_t> ("9223372036854775808", 10);
    this->error_5<uint64_t>("18446744073709551616", 10);
    // base = 16
    this->error_5<int32_t> ("80000000", 16);
    this->error_5<uint32_t>("100000000", 16);
    this->error_5<int64_t> ("8000000000000000", 16);
    this->error_5<uint64_t>("10000000000000000", 16);
    // base = 8
    this->error_5<int32_t> ("20000000000", 8);
    this->error_5<uint32_t>("40000000000", 8);
    this->error_5<int64_t> ("1000000000000000000000", 8);
    this->error_5<uint64_t>("2000000000000000000000", 8);
    // base = 2
    this->error_5<int32_t> ("10000000000000000000000000000000", 2);
    this->error_5<uint32_t>("100000000000000000000000000000000", 2);
    this->error_5<int64_t> ("1000000000000000000000000000000000000000000000000000000000000000", 2);
    this->error_5<uint64_t>("10000000000000000000000000000000000000000000000000000000000000000", 2);
    // negative
    this->error_5<int32_t> ("-2147483649", 10);
    this->error_5<int64_t> ("  -9223372036854775809", 10);
    this->error_5<int64_t> ("-99999999999999999999999999999999", 10);
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(string_to_integer, split)
{
    // base = 10
    std::vector<int> result = this->split("123 456 789", 10);
    ASSERT_EQ(result.size(), 3u);
    ASSERT_EQ(result[0], 123);
    ASSERT_EQ(result[1], 456);
    ASSERT_EQ(result[2], 789);
    result = this->split(";123;456;789;", 10);
    ASSERT_EQ(result.size(), 3u);
    ASSERT_EQ(result[0], 123);
    ASSERT_EQ(result[1], 456);
    ASSERT_EQ(result[2], 789);
    result = this->split("123abc;456bcd;789efg;", 10);
    ASSERT_EQ(result.size(), 3u);
    ASSERT_EQ(result[0], 123);
    ASSERT_EQ(result[1], 456);
    ASSERT_EQ(result[2], 789);

    // base = 2
    result = this->split("101 110 111 ", 2);
    ASSERT_EQ(result.size(), 3u);
    ASSERT_EQ(result[0], 0b101);
    ASSERT_EQ(result[1], 0b110);
    ASSERT_EQ(result[2], 0b111);
    result = this->split(" 1014 1103 1112 ", 2);
    ASSERT_EQ(result.size(), 3u);
    ASSERT_EQ(result[0], 0b101);
    ASSERT_EQ(result[1], 0b110);
    ASSERT_EQ(result[2], 0b111);
    // base = 8
    result = this->split("123 456 789", 8);
    ASSERT_EQ(result.size(), 3u);
    ASSERT_EQ(result[0], 0123);
    ASSERT_EQ(result[1], 0456);
    ASSERT_EQ(result[2], 07);
    result = this->split(" 12389 456abc 78edf ", 8);
    ASSERT_EQ(result.size(), 3u);
    ASSERT_EQ(result[0], 0123);
    ASSERT_EQ(result[1], 0456);
    ASSERT_EQ(result[2], 07);
    // base = 16
    result = this->split("12345 6789a bcedf", 16);
    ASSERT_EQ(result.size(), 3u);
    ASSERT_EQ(result[0], 0x12345);
    ASSERT_EQ(result[1], 0x6789a);
    ASSERT_EQ(result[2], 0xbcedf);
    result = this->split("@12345;; 6789a&^ bcedf!@", 16);
    ASSERT_EQ(result.size(), 3u);
    ASSERT_EQ(result[0], 0x12345);
    ASSERT_EQ(result[1], 0x6789a);
    ASSERT_EQ(result[2], 0xbcedf);

    // next: the next digit of the base, NULL if there is none.
    const char* text = "xyz 9a";
    ASSERT_EQ(eco::string_to_integer<int>::next(text, 10), text + 4);
    ASSERT_EQ(eco::string_to_integer<int>::next(text, 8), nullptr);
    ASSERT_EQ(eco::string_to_integer<int>::next(text, 36), text);
    ASSERT_EQ(eco::string_to_integer<int>::next("", 10), nullptr);
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(string_to_integer, normal)
{
    // zero
    this->zero(0);
    this->zero(10);
    this->zero(2);
    this->zero(8);
    this->zero(16);

    // max/min value
    this->value<int32_t>(10, "2147483647", INT32_MAX);
    this->value<int32_t>(10, "-2147483648", INT32_MIN);
    this->value<uint32_t>(10, "4294967295", UINT32_MAX);
    this->value<int64_t>(10, "9223372036854775807", INT64_MAX);
    this->value<int64_t>(10, "-9223372036854775808", INT64_MIN);
    this->value<uint64_t>(10, "18446744073709551615", UINT64_MAX);

    // positive
    this->value(0, "123", 123);
    this->value(0,  "    123", 123);
    this->value(0,  "    0000123", 0123);
    this->value(10, "123", 123);
    this->value(10, "    0000123", 123);
    this->value(8,  "123", 0123);
    this->value(8,  "    0000123", 0123);
    this->value(16, "123", 0x123);
    this->value(16, "    0000123", 0x123);
    this->value(2,  "1101", 0b1101);
    this->value(2,  "    00001101", 0b1101);

    // negative
    this->value(0, "-123", -123);
    this->value(0, "    -123", -123);
    this->value(0, "    -0000123", -0123);
    this->value(10, "-123", -123);
    this->value(10, "    -0000123", -123);
    this->value(8, "-123", -0123);
    this->value(8, "    -0000123", -0123);
    this->value(16, "-123", -0x123);
    this->value(16, "    -0000123", -0x123);
    this->value(2, "-1101", -0b1101);
    this->value(2, "    -00001101", -0b1101);

    // other bases, upper and lower case, spaces in front
    this->value(36, "zZ", 35 * 36 + 35);
    this->value(36, "-Hello", -29234652);
    this->value(3, "+2101", 64);
    this->value(16, "\t\r\n dEaDbEeF", 0xDEADBEEFu);
    this->value<uint64_t>(16, "FFFFFFFFFFFFFFFF", UINT64_MAX);

    // the text isn't null-terminated.
    const char* text = "1234567890";
    for (uint32_t size = 1; size <= 10; ++size)
    {
        eco::string_to_integer<int64_t> a(eco::string_view(text, size));
        ASSERT_EQ(a.error, 0);
        ASSERT_EQ(a.value, atoll(std::string(text, size).c_str()));
    }
    ASSERT_EQ(eco::string_to_integer<int>(eco::string_view(text, 0)).error, -1);
}


////////////////////////////////////////////////////////////////////////////////
// base 0: the base is detected by the prefix, "0x" is 16, "0b" is 2, "0" is
// 8, or else it is 10.
TEST_F(string_to_integer, base_prefix)
{
    this->value(0, "0x1F", 0x1F);
    this->value(0, "0X1f", 0x1F);
    this->value(0, "-0xff", -0xFF);
    this->value(0, "  +0x0", 0);
    this->value(0, "0b101", 5);
    this->value(0, "0B11", 3);
    this->value(0, "-0b1", -1);
    this->value(0, "017", 15);
    this->value(0, "0", 0);
    this->value(0, "00", 0);
    this->value(0, "19", 19);
    this->value<int32_t>(0, "-0X80000000", INT32_MIN);
    this->value<uint64_t>(0, "0xFFFFFFFFFFFFFFFF", UINT64_MAX);
    this->value<int64_t>(0, "-0B1000000000000000"
        "000000000000000000000000000000000000000000000000", INT64_MIN);
    this->error_5<int32_t>("0x80000000", 0);
    this->error_5<uint32_t>("0b100000000000000000000000000000000", 0);

    // it is a prefix only if a digit follows it: or else it is the number
    // 0 (base 8) in front of an invalid char.
    const char* c = "0x";
    this->error_4<int>(c, 0, 0, c + 1);
    c = "0xg";
    this->error_4<int>(c, 0, 0, c + 1);
    c = "0b";
    this->error_4<int>(c, 0, 0, c + 1);
    c = "0b2";
    this->error_4<int>(c, 0, 0, c + 1);
    c = "-0x-1";
    this->error_4<int>(c, 0, 0, c + 2);
    // base 8 and 10 stop at the first invalid digit.
    c = "018";
    this->error_4<int>(c, 0, 1, c + 2);
    c = "1f";
    this->error_4<int>(c, 0, 1, c + 1);

    // the prefix belongs to base 0 only: in base 16 'x' isn't a digit, and
    // "0b1" is the number 0xB1.
    c = "0x1F";
    this->error_4<int>(c, 16, 0, c + 1);
    this->value(16, "0b1", 0xB1);
    c = "0b1";
    this->error_4<int>(c, 2, 0, c + 1);

    // the end of the text is behind the "0": no read behind it.
    for (const char* text : { "0", "-0", "0x", "0b", "0X1", "0B1", " +0" })
    {
        this->check(text, 0);
    }
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(string_to_integer, limits)
{
    this->limits<int32_t>();
    this->limits<uint32_t>();
    this->limits<int64_t>();
    this->limits<uint64_t>();
}


////////////////////////////////////////////////////////////////////////////////
// the fast path handles the digits that can't overflow uint64_t (19 digits in
// base 10, 64 in base 2 ...), a longer text takes the slow path: zeros in
// front, an overflow, or a number in front of other text.
TEST_F(string_to_integer, long_digits)
{
    cast_test::random rand(21);
    for (int base : { 10, 2, 8, 16, 3, 7, 36 })
    {
        const char* const chars = "0123456789abcdefghijklmnopqrstuvwxyz";
        for (int zeros = 0; zeros <= 70; ++zeros)
        {
            for (int count = 0; count <= 70; count += 1 + (count > 24) * 5)
            {
                std::string text(static_cast<size_t>(zeros), '0');
                for (int i = 0; i < count; ++i)
                {
                    text += chars[rand(base)];
                }
                this->check(text, base);
                this->check("-" + text, base);
                this->check(text + " 12345678901234567890", base);
                this->check(text + "~", base);
            }
        }
    }

    // examples
    this->value(10, "00000000000000000000000000000000000000000042", 42);
    this->value<uint64_t>(10, "000018446744073709551615", UINT64_MAX);
    this->error_5<uint64_t>("000018446744073709551616", 10);
    this->error_5<uint64_t>("99999999999999999999", 10);
    this->error_5<uint64_t>("100000000000000000000", 10);
    const char* c = "1234567890123456789 1234567890";
    this->error_4<int64_t>(c, 10, 1234567890123456789ll, c + 19);
}


////////////////////////////////////////////////////////////////////////////////
// texts that look like a number, but are not (only) an integer.
TEST_F(string_to_integer, odd_text)
{
    const char* const texts[] = {
        // signs and spaces
        "++123", "--123", "+-123", "-+123", "+ 1", "- 1", " +0", " -0",
        "123 ", " 123 ", "\t-123\n", "1 000 000", "+123 456",
        // other kinds of number
        "1.23", "1e5", "1E10", "1.23e-4", "0x123", "0b101", "0xDEADBEEF",
        "inf", "-inf", "NaN", "null", "true",
        // separators
        "12,34", "1,000,000", "1_234", "1'000'000", "1-234-567", "1/2/3",
        "1:2:3", "12a34b56c", "abc123",
        // not ascii: full width digits, arabic digits, circled digits
        "\xEF\xBC\x91\xEF\xBC\x92\xEF\xBC\x93", "\xD9\xA1\xD9\xA2\xD9\xA3",
        "\xE2\x91\xA0", "1\xEF\xBC\x91", "\x80", "\xFF" "1",
        // symbols
        "!", "@", "#", "$", "%", "^", "&", "*", "(", ")", "/", ":", "`", "{" };
    for (const char* text : texts)
    {
        for (int base : { 10, 0, 16, 2, 36 })
        {
            this->check(text, base);
        }
    }

    // examples
    const char* c = "1,000,000";
    this->error_4<int32_t>(c, 10, 1, c + 1);
    c = "1e5";
    this->error_4<int32_t>(c, 10, 1, c + 1);
    this->value(16, "1e5", 0x1E5);
    c = "\xEF\xBC\x91\xEF\xBC\x92";
    this->error_4<int32_t>(c, 10, 0, c);
}


////////////////////////////////////////////////////////////////////////////////
// random texts in all the bases against the model, and against libc if the
// whole text is a number.
TEST_F(string_to_integer, random)
{
    typedef unsigned __int128 uint128_t;
    cast_test::random rand(22);
    const char* const spaces[] = { " ", "\t", "\n", "\r", "  ", " \t\r\n" };
    const char* const prefix[] = { "0x", "0X", "0b", "0B", "0", "x", "b" };
    const std::string tails[] = { " ", "x", "-", "+", ".", ":", "/", "@", "g",
        "\x80", "\xff", std::string(1, '\0'), "_12", " 99" };
    const uint128_t limits[] = { INT32_MAX, UINT32_MAX, INT64_MAX, UINT64_MAX };

    for (uint64_t i = 0; i < cast_test::scaled(300000); ++i)
    {
        // the base of the digits and the base of the cast are usually same.
        const int digit_base = static_cast<int>(2 + rand(35));
        int base = digit_base;
        switch (rand(12))
        {
        case 0: base = 0; break;
        case 1: base = static_cast<int>(rand(40)); break;
        case 2: base = (rand(2) != 0) ? 10 : 16; break;
        }

        std::string text;
        if (rand(6) == 0) { text += spaces[rand(6)]; }
        switch (rand(6))
        {
        case 0: text += '-'; break;
        case 1: text += '+'; break;
        }
        if (rand(10) == 0) { text += prefix[rand(7)]; }
        if (rand(8) == 0)  { text += std::string(rand(rand(4) == 0 ? 80 : 4), '0'); }
        switch (rand(4))
        {
        case 0:     // around the limit of a type
            text += digits(limits[rand(4)] + rand(5) - 2, digit_base, rand(2) != 0);
            break;
        case 1:     // a number of any size
            text += digits(rand.bits(), digit_base, rand(2) != 0);
            break;
        case 2:     // more than 64 bits
            text += digits((static_cast<uint128_t>(rand.bits()) << 64) | rand(),
                digit_base, rand(2) != 0);
            break;
        default:    // random digits, or no digit
            for (uint64_t n = rand(rand(4) == 0 ? 70 : 12); n > 0; --n)
            {
                text += "0123456789abcdefghijklmnopqrstuvwxyz"[rand(digit_base)];
            }
            break;
        }
        if (rand(6) == 0) { text += tails[rand(14)]; }
        this->check(text, base);

        // libc: the whole text is a number of this base.
        const outcome want = model<int64_t>(text, base);
        if (base >= 2 && want.error == 0)
        {
            errno = 0;
            const long long v = strtoll(text.c_str(), nullptr, base);
            ASSERT_EQ(errno, 0) << text;
            ASSERT_EQ(static_cast<uint64_t>(v), want.value) << text;
        }
        const outcome uwant = model<uint64_t>(text, base);
        if (base >= 2 && uwant.error == 0)
        {
            errno = 0;
            const unsigned long long v = strtoull(text.c_str(), nullptr, base);
            ASSERT_EQ(errno, 0) << text;
            ASSERT_EQ(static_cast<uint64_t>(v), uwant.value) << text;
        }
        else if (base >= 2 && uwant.error == -5)
        {
            errno = 0;
            strtoull(text.c_str(), nullptr, base);
            ASSERT_EQ(errno, ERANGE) << text;
        }
    }
}


////////////////////////////////////////////////////////////////////////////////
// integer -> text -> integer gives the integer back, in all the bases.
TEST_F(string_to_integer, round_trip)
{
    cast_test::random rand(23);
    std::vector<uint64_t> values = { 0, 1, UINT64_MAX, INT64_MAX,
        uint64_t{1} << 63, INT32_MAX, uint64_t{1} << 31, UINT32_MAX };
    for (uint64_t i = 0; i < cast_test::scaled(5000); ++i)
    {
        values.push_back(rand.bits());
        values.push_back(0 - rand.bits());
    }
    for (uint64_t v : values)
    {
        this->round_trip(static_cast<int32_t>(v), rand);
        this->round_trip(static_cast<uint32_t>(v), rand);
        this->round_trip(static_cast<int64_t>(v), rand);
        this->round_trip(v, rand);
    }
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(string_to_integer, error_message)
{
    eco::string_to_integer<int32_t> a("12");
    ASSERT_STREQ(a.error_message(), "");
    a.cast(" ");
    ASSERT_STREQ(a.error_message(), "string number is empty");
    a.cast("1", 99);
    ASSERT_STREQ(a.error_message(), "base must be 0, or in [2, 36]");
    a.cast("1 ");
    ASSERT_STREQ(a.error_message(), "string has invalid number char");
    a.cast("12345678901");
    ASSERT_STREQ(a.error_message(), "string number is too large");
    eco::string_to_integer<uint32_t> b("-1");
    ASSERT_STREQ(b.error_message(), "signed number match with unsigned type");
}
