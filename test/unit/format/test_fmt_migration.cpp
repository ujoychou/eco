/*******************************************************************************
@ name
    test_fmt_migration.cpp

@ function
    eco::format and eco::sprintf against upstream fmt (test/3rd/fmt): random
    formats and arguments. If both of them accept a format, the texts must be
    the same; the known differences are listed in "differences".

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include "../cast/cast_test.hpp"
#include <eco/format.hpp>
#include <fmt/format.h>
#include <fmt/printf.h>
#include <cmath>
#include <initializer_list>


namespace {
////////////////////////////////////////////////////////////////////////////////
class fmt_migration : public ::testing::Test
{
public:
    cast_test::random   rand{21};
    cast_test::mismatch bad;
    uint64_t            same = 0;       // both of them accept the format

    void TearDown() override
    {
        EXPECT_EQ(bad.count, 0u) << bad.details.str();
        EXPECT_GT(same, 0u);
    }

    template<typename... args_t>
    static std::string fmt_format(const std::string& f, const args_t&... args)
    {
        try { return fmt::format(fmt::runtime(f), args...); }
        catch (const fmt::format_error&) { return "{!"; }
    }
    template<typename... args_t>
    static std::string fmt_printf(const std::string& f, const args_t&... args)
    {
        try { return fmt::sprintf(fmt::string_view(f), args...); }
        catch (const fmt::format_error&) { return "{!"; }
    }

    void compare(const std::string& f,
        const std::string& eco, const std::string& fmt)
    {
        if (eco.find("{!") != std::string::npos || fmt == "{!") { return; }
        ++same;
        if (eco != fmt)
        {
            bad.add() << "'" << f << "' eco='" << eco << "' fmt='" << fmt << "'";
        }
    }
    template<typename... args_t>
    void format(const std::string& f, const args_t&... args)
    {
        compare(f, eco::format(f.c_str(), args...), fmt_format(f, args...));
    }
    template<typename... args_t>
    void printf(const std::string& f, const args_t&... args)
    {
        compare(f, eco::sprintf(f.c_str(), args...), fmt_printf(f, args...));
    }

public:
    const char* pick(std::initializer_list<const char*> list)
    {
        return list.begin()[rand(list.size())];
    }

    // "{:[[fill]align][sign][#][0][width]"
    std::string spec()
    {
        std::string s = "{:";
        s += pick({ "", "", "<", ">", "^", "*<", "*>", "*^", "\xE4\xB8\xAD^",
            "0<", "-^", "<<" });
        s += pick({ "", "", "", "+", "-", " " });
        s += pick({ "", "", "", "#" });
        s += pick({ "", "", "0" });
        if (rand(2)) { s += std::to_string(1 + rand(30)); }
        return s;
    }
    // "%[flags][width][.precision]"
    std::string flags()
    {
        std::string s = "%";
        for (uint64_t i = rand(4); i > 0; --i)
        {
            s += pick({ "-", "+", " ", "#", "0" });
        }
        if (rand(2)) { s += std::to_string(1 + rand(25)); }
        if (rand(3) == 0) { s += "." + std::to_string(rand(20)); }
        return s;
    }
    double number()
    {
        switch (rand(6))
        {
        case 0: return cast_test::double_of(rand());
        case 1: return static_cast<double>(rand(100000)) / 8;
        case 2: return static_cast<double>(rand.bits())
            / std::pow(10.0, static_cast<double>(rand(20)));
        case 3: return rand(2) ? 0.0 : -0.0;
        case 4: return rand(2) ? INFINITY : -INFINITY;
        }
        return (static_cast<double>(rand(1000)) + 0.5)
            * std::pow(10.0, static_cast<double>(rand(12)) - 6);
    }
};


////////////////////////////////////////////////////////////////////////////////
TEST_F(fmt_migration, format)
{
    const char* const text = "h\xC3\xA9llo\xE4\xB8\xAD\xE6\x96\x87 w";
    for (uint64_t i = 0, n = cast_test::scaled(30000); i < n; ++i)
    {
        const std::string s = spec();
        std::string f = s + pick(
            { "", "", "d", "x", "X", "b", "B", "o", "c", "s", "p", "q" }) + "}";
        format(f, static_cast<int>(rand.bits()));
        format(f, static_cast<unsigned>(rand.bits()));
        format(f, static_cast<long long>(rand.bits()));
        format(f, static_cast<unsigned long long>(rand.bits()));
        format(f, rand(2) != 0);
        format(f, static_cast<char>(' ' + rand(90)));
        format(f, reinterpret_cast<const void*>(rand.bits()));

        f = s + (rand(2) ? "" : "." + std::to_string(rand(20))) + "}";
        format(f, text);
        format(f, std::string("\xE4\xB8\xAD" "abc\xF0\x9F\x98\x80z"));

        // the type or the precision is set, see "differences".
        f = s + "." + std::to_string(rand(rand(8) ? 20 : 400));
        f += pick({ "", "e", "E", "f", "F", "g", "G" });
        f += "}";
        const double v = number();
        format(f, v);
        format(f, static_cast<float>(v));
    }
}

TEST_F(fmt_migration, printf)
{
    for (uint64_t i = 0, n = cast_test::scaled(30000); i < n; ++i)
    {
        const std::string s = flags();
        const std::string f = s
            + pick({ "", "hh", "h", "l", "ll", "j", "z", "t" })
            + pick({ "d", "i", "u", "x", "X", "o" });
        printf(f, static_cast<int>(rand.bits()));
        printf(f, static_cast<unsigned>(rand.bits()));
        printf(f, static_cast<long long>(rand.bits()));
        printf(f, static_cast<unsigned long long>(rand.bits()));
        printf(f, static_cast<short>(rand()));
        printf(f, static_cast<char>(rand(128)));
        printf(f, rand(2) != 0);
        printf(f, 0);
        printf(s + pick({ "e", "E", "f", "F", "g", "G" }), number());
        printf(s + "s", "h\xC3\xA9llo w");
        printf(s + "s", std::string("abc"));
        printf(s + "c", 'x');
        printf(s + "p", reinterpret_cast<const void*>(rand.bits() | 1));
    }
}

// random parts: index, dynamic width, escape and wrong formats.
TEST_F(fmt_migration, structure)
{
    for (uint64_t i = 0, n = cast_test::scaled(100000); i < n; ++i)
    {
        std::string f;
        std::string p;
        for (uint64_t k = 1 + rand(9); k > 0; --k)
        {
            f += pick({ "{", "}", "{{", "}}", ":", "0", "1", "{}", "{:", "a",
                ".", "{0}", "<", "d", "{1}", "5", "{:{}}" });
            p += pick({ "%", "%%", "$", "*", "0", "1", "2", ".", "d", "s", "-",
                "l", "%d", "%1$d", "5", "%*d" });
        }
        format(f, 42, 7);
        printf(p, 42, 7);
    }
}

// every char: the columns of the terminal.
TEST_F(fmt_migration, columns)
{
    for (uint32_t c = 0x80; c < 0x110000; ++c)
    {
        if (c >= 0xD800 && c < 0xE000) { continue; }
        std::string s;
        const auto follow = [&s](uint32_t v)
        {
            s += static_cast<char>(0x80 | (v & 0x3F));
        };
        if (c < 0x800)
        {
            s += static_cast<char>(0xC0 | (c >> 6));
        }
        else if (c < 0x10000)
        {
            s += static_cast<char>(0xE0 | (c >> 12));
            follow(c >> 6);
        }
        else
        {
            s += static_cast<char>(0xF0 | (c >> 18));
            follow(c >> 12);
            follow(c >> 6);
        }
        follow(c);
        format("{:4}", s);
    }
}


////////////////////////////////////////////////////////////////////////////////
// They are on purpose: update this list if the behaviour is changed.
TEST_F(fmt_migration, differences)
{
    same = 1;
    // 1. a float without type and precision is the same as "out << v".
    EXPECT_EQ(eco::format("{} {}", 1e30, INFINITY), "1E30 Infinity");
    EXPECT_EQ(fmt_format("{} {}", 1e30, INFINITY), "1e+30 inf");
    // 2. eco never throws, the error is in the text.
    EXPECT_EQ(eco::format("{:q}", 1), "{!invalid format specifier}{:q}");
    EXPECT_EQ(fmt_format("{:q}", 1), "{!");
    // 3. a null "char*" is a text, fmt throws.
    const char* const null = nullptr;
    EXPECT_EQ(eco::format("{}", null), "(null)");
    EXPECT_EQ(fmt_format("{}", null), "{!");
    // 4. a flag of numbers is an error for the text of a bool.
    EXPECT_EQ(eco::format("{:06}", true), "{!invalid format specifier}{:06}");
    EXPECT_EQ(fmt_format("{:06}", true), "00true");
    // 5. "%p" of a "char*" ignores the precision; fmt reads the text, and throws.
    const char* const p = "abcdefgh";
    EXPECT_EQ(eco::sprintf("%.5p", p), eco::sprintf("%p", p));
    EXPECT_EQ(fmt_printf("%.5p", p), "{!");
}


////////////////////////////////////////////////////////////////////////////////
} // namespace
