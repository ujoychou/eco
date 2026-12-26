/*******************************************************************************
@ name
    test_string_input.cpp

@ function
    eco::string_input, eco::format_output, and the classes with format_t.

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include "../cast/cast_test.hpp"
#include <eco/format.hpp>
#include <eco/string.hpp>


namespace {
////////////////////////////////////////////////////////////////////////////////
TEST(string_input, no_buffer)
{
    eco::string_input out;
    out << "abc" << 1 << 'c';
    out.format("{}", 1).printf("%d", 2);
    EXPECT_STREQ(out.c_str(), "");
    EXPECT_EQ(out.size(), 0u);
    EXPECT_EQ(out.capacity(), 0u);
    EXPECT_TRUE(out.truncated());

    char c = 'x';
    out.reset(&c, 0);
    out << "abc";
    EXPECT_EQ(c, 'x');
    out.reset(&c, 1);       // only '\0'
    out << "abc";
    EXPECT_EQ(c, '\0');
    EXPECT_TRUE(out.truncated());
}

TEST(string_input, append)
{
    char buff[8];
    eco::string_input out(buff, sizeof(buff));
    EXPECT_STREQ(buff, "");
    EXPECT_EQ(out.capacity(), 7u);
    out.append("ab", 2).append('c', 3);
    EXPECT_STREQ(buff, "abccc");
    EXPECT_EQ(out.left(), 2u);
    out.append("de", 2);                // exactly full, it isn't truncated
    EXPECT_STREQ(buff, "abcccde");
    EXPECT_EQ(out.left(), 0u);
    EXPECT_FALSE(out.truncated());
    out.append("", 0).append('x', 0);
    EXPECT_FALSE(out.truncated());
    out.append('f', 1);
    EXPECT_TRUE(out.truncated());
    EXPECT_STREQ(buff, "abcccde");

    out.clear();
    EXPECT_TRUE(out.empty());
    EXPECT_FALSE(out.truncated());
    out << "12345678";
    EXPECT_STREQ(buff, "1234567");
    EXPECT_TRUE(out.truncated());
}

TEST(string_input, extend)
{
    char buff[8];
    eco::string_input out(buff, sizeof(buff));
    EXPECT_EQ(out.extend(8), nullptr);
    EXPECT_TRUE(out.empty());
    memcpy(out.extend(7), "abcdefg", 7);
    EXPECT_STREQ(buff, "abcdefg");
    EXPECT_EQ(out.extend(1), nullptr);
    EXPECT_FALSE(out.truncated());
}

// every size of the short copy, asan reports a wrong read.
TEST(string_input, append_sizes)
{
    const std::string text = "0123456789abcdefghijklmnopqrstuvwxyz";
    for (size_t n = 0; n <= text.size(); ++n)
    {
        const cast_test::exact_text part(text.substr(0, n));
        std::unique_ptr<char[]> buff(new char[n + 1]);
        eco::string_input out(buff.get(), static_cast<uint32_t>(n + 1));
        out.append(part.data(), part.size());
        ASSERT_EQ(std::string(out.c_str()), text.substr(0, n));
        ASSERT_FALSE(out.truncated());
    }
}

TEST(string_input, stream)
{
    char buff[256];
    eco::string_input out(buff, sizeof(buff));
    out << true << 'c' << int8_t(-1) << uint8_t(2) << int16_t(-3)
        << uint16_t(4) << -5 << 6u << int64_t(-7) << uint64_t(8);
    EXPECT_STREQ(buff, "1c-12-34-56-78");
    out.clear();
    out << 1.5 << ' ' << 0.1f << ' ' << 1e30 << ' ' << std::string("s")
        << eco::string_view("v") << eco::group(1) << eco::square("x");
    EXPECT_STREQ(buff, "1.5 0.1 1E30 sv(1)[x]");
}

// Nothing is written behind the truncated text, even if it is short enough:
// "abcdefgh" + "x" must not be "abcx".
TEST(string_input, truncated_text_is_a_prefix)
{
    char buff[8];
    eco::string_input out(buff, sizeof(buff));
    out << "abcde\xE4\xB8\xAD";
    EXPECT_STREQ(buff, "abcde");
    EXPECT_EQ(out.left(), 0u);
    out << "x" << 'y';
    EXPECT_STREQ(buff, "abcde");
}

// every capacity: a valid prefix, whole utf-8 chars, no write out of range.
TEST(string_input, every_capacity)
{
    const std::string text =
        "a\xC3\xA9" "b\xE4\xB8\xAD\xE6\x96\x87" "c\xF0\x9F\x98\x80" "d";
    for (uint32_t n = 1; n <= text.size() + 2; ++n)
    {
        std::unique_ptr<char[]> buff(new char[n]);      // asan
        eco::string_input out(buff.get(), n);
        out.append(text.data(), static_cast<uint32_t>(text.size()));
        const std::string got = out.c_str();
        ASSERT_EQ(got.size(), out.size());
        ASSERT_EQ(got, text.substr(0, got.size()));
        ASSERT_EQ(out.truncated(), n <= text.size());
        // the cut is in front of a char, and it is the last possible one.
        size_t want = std::min<size_t>(n - 1, text.size());
        while (want < text.size() && (text[want] & 0xC0) == 0x80) { --want; }
        ASSERT_EQ(got.size(), want) << n;

        out.clear();
        out.format("{}|{:>5}|{:.2f}", "ab", 42, 1.5);
        ASSERT_EQ(std::string(out.c_str()),
            std::string("ab|   42|1.50").substr(0, n - 1));
    }
}

// it isn't utf-8 text: only following bytes.
TEST(string_input, invalid_utf8)
{
    char buff[8];
    eco::string_input out(buff, sizeof(buff));
    out.append(std::string(20, '\x80').data(), 20);
    EXPECT_EQ(out.size(), 7u);
}


////////////////////////////////////////////////////////////////////////////////
TEST(format_output, flush)
{
    std::string text;
    eco::format_output<std::string> out(text);
    std::string want;
    for (int i = 0; i < 1000; ++i)
    {
        out << i << ',';
        want += std::to_string(i) + ",";
    }
    out.append('x', 1000);
    want.append(1000, 'x');
    out << std::string(3000, 'y');
    want.append(3000, 'y');
    out.flush();
    EXPECT_EQ(text, want);
    EXPECT_FALSE(out.truncated());

    EXPECT_EQ(eco::format("{:5000}|", 1), std::string(4999, ' ') + "1|");
    EXPECT_EQ(eco::format("{:.1000f}", 0.5), "0.5" + std::string(999, '0'));
}

TEST(format_output, format_t)
{
    eco::string s;
    s << "x=" << 1.5;
    s.format(" {}", 7).printf(" %d", 8) << '.';
    EXPECT_STREQ(s.c_str(), "x=1.5 7 8.");

    std::string text = ">";
    eco::input<std::string> in(text);
    in << 'c' << 3;
    in.format("[{:3}]", 'z').append('-', 2);
    EXPECT_EQ(text, ">c3[z  ]--");

    eco::format_to(text, "{}", 1);
    eco::printf_to(text, "%02d", 2);
    EXPECT_EQ(text, ">c3[z  ]--102");
}


////////////////////////////////////////////////////////////////////////////////
TEST(cast, c_str)
{
    EXPECT_STREQ(eco::c_str(-12).value(), "-12");
    EXPECT_STREQ(eco::c_str(1.5).value(), "1.5");
    EXPECT_STREQ(eco::c_str(1.25, 1).value(), "1.3");
    EXPECT_STREQ(eco::c_str(1234.5, 2, true).value(), "1.23E3");
    // the precision is limited to 17.
    EXPECT_STREQ(eco::c_str(-0.5, 300).value(), "-0.50000000000000000");
    EXPECT_EQ(eco::cast(0.5, 1, true), "50.0%");
    EXPECT_EQ(eco::cast(0.5L), "0.5");
}


////////////////////////////////////////////////////////////////////////////////
} // namespace
