/*******************************************************************************
@ name
    test_format.cpp

@ function
    eco::format: the "{}" style. The cases follow test/format-test.cc of fmt.

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include "../cast/cast_test.hpp"
#include <eco/format.hpp>
#include <climits>
#include <cmath>
#include <limits>


namespace format_test {
struct point { int x; int y; };
inline eco::string_input& operator<<(eco::string_input& out, const point& v)
{
    return out << '(' << v.x << ',' << v.y << ')';
}
enum color { red = 3 };
enum class level { high = 7 };
inline eco::string_input& operator<<(eco::string_input& out, const level& v)
{
    return out << 'L' << static_cast<int>(v);
}
} // namespace format_test


namespace {
using eco::format;
////////////////////////////////////////////////////////////////////////////////
TEST(format, text)
{
    EXPECT_EQ(format(""), "");
    EXPECT_EQ(format("test"), "test");
    EXPECT_EQ(format("{{"), "{");
    EXPECT_EQ(format("before {{"), "before {");
    EXPECT_EQ(format("}} after"), "} after");
    EXPECT_EQ(format("{{}}"), "{}");
    EXPECT_EQ(format("{{{}}}", 42), "{42}");
}

TEST(format, index)
{
    EXPECT_EQ(format("{0}", 42), "42");
    EXPECT_EQ(format("{2}{1}{0}", 'a', 'b', 'c'), "cba");
    EXPECT_EQ(format("{0}{1}{0}", "abra", "cad"), "abracadabra");
    EXPECT_EQ(format("{}{}{}", 'a', 'b', 'c'), "abc");
    EXPECT_EQ(format("{1:{0}}|", 4, 42), "  42|");
}

TEST(format, types)
{
    EXPECT_EQ(format("{} {}", true, false), "true false");
    EXPECT_EQ(format("{:d} {:s}", true, true), "1 true");
    EXPECT_EQ(format("{} {}", INT_MIN, INT_MAX), "-2147483648 2147483647");
    EXPECT_EQ(format("{} {}", LLONG_MIN, ULLONG_MAX),
        "-9223372036854775808 18446744073709551615");
    EXPECT_EQ(format("{} {}", static_cast<signed char>(-1),
        static_cast<unsigned char>(200)), "-1 200");
    EXPECT_EQ(format("{} {} {} {}", short(-1), static_cast<unsigned short>(2),
        3L, 4UL), "-1 2 3 4");
    EXPECT_EQ(format("{} {}", "cstr", std::string("a\0b", 3)),
        std::string("cstr a\0b", 8));
    EXPECT_EQ(format("{}", eco::string_view("view")), "view");
    EXPECT_EQ(format("{}", static_cast<const char*>(nullptr)), "(null)");
    char text[] = "array";
    EXPECT_EQ(format("{} {}", text, &text[2]), "array ray");
#if __cplusplus >= 201703L
    EXPECT_EQ(format("{}", std::string_view("std")), "std");
#endif
    EXPECT_EQ(format("{}", format_test::red), "3");
}

TEST(format, custom)
{
    const format_test::point p = { 1, -2 };
    EXPECT_EQ(format("{}", p), "(1,-2)");
    EXPECT_EQ(format("{:>8}|{:*<8}|{:^8}|", p, p, p),
        "  (1,-2)|(1,-2)**| (1,-2) |");
    EXPECT_EQ(format("{:.3}", p), "(1,");
    EXPECT_EQ(format("{}", format_test::level::high), "L7");
}


////////////////////////////////////////////////////////////////////////////////
TEST(format, align)
{
    EXPECT_EQ(format("{0:<4}|{0:>4}|{0:^5}|{0:4}", 42), "42  |  42| 42  |  42");
    EXPECT_EQ(format("{0:<4}|{0:>4}|{0:^4}|{0:4}", "ab"), "ab  |  ab| ab |ab  ");
    EXPECT_EQ(format("{0:3}|{0:>3}", 'c'), "c  |  c");
    EXPECT_EQ(format("{:6}|", true), "true  |");
    EXPECT_EQ(format("{:**^5}", 1).find("{!"), 0u);
    EXPECT_EQ(format("{:*^5}", 1), "**1**");
    EXPECT_EQ(format("{:<<4}", 1), "1<<<");
    EXPECT_EQ(format("{:\xE2\x98\x83>4}", 1),
        "\xE2\x98\x83\xE2\x98\x83\xE2\x98\x83" "1");
}

TEST(format, columns)
{
    // a cjk char or an emoji has 2 columns.
    const char* const cjk = "\xE4\xB8\xAD\xE6\x96\x87";
    EXPECT_EQ(format("{:6}|", cjk), std::string(cjk) + "  |");
    EXPECT_EQ(format("{:>3}|", "\xC3\xA9"), "  \xC3\xA9|");
    EXPECT_EQ(format("{:3}|", "\xF0\x9F\x9A\x80"), "\xF0\x9F\x9A\x80 |");
    EXPECT_EQ(format("{:.2}|{:.3}|{:.4}|", cjk, cjk, cjk),
        "\xE4\xB8\xAD|\xE4\xB8\xAD|" + std::string(cjk) + "|");
    EXPECT_EQ(format("{:.0}|{:.9}|", cjk, "ab"), "|ab|");
    // an invalid byte is one char.
    EXPECT_EQ(format("{:4}|", "a\xE4"), "a\xE4  |");
}

TEST(format, integer)
{
    EXPECT_EQ(format("{0:x} {0:X} {0:#x} {0:#X}", 0xBEEF),
        "beef BEEF 0xbeef 0XBEEF");
    EXPECT_EQ(format("{0:b} {0:#b} {0:#B}", 5), "101 0b101 0B101");
    EXPECT_EQ(format("{0:o} {0:#o} {1:#o}", 8, 0), "10 010 0");
    EXPECT_EQ(format("{:x} {:b}", -255, -1), "-ff -1");
    EXPECT_EQ(format("{:b}", ULLONG_MAX), std::string(64, '1'));
    EXPECT_EQ(format("{:#b}", LLONG_MIN), "-0b1" + std::string(63, '0'));
    EXPECT_EQ(format("{0:+} {0:-} {0: }", 42), "+42 42  42");
    EXPECT_EQ(format("{0:+} {0:-} {0: }", -42), "-42 -42 -42");
    EXPECT_EQ(format("{:05} {:+05} {:#06x}", -42, 42, 0x2A),
        "-0042 +0042 0x002a");
    EXPECT_EQ(format("{:<05}|", 42), "42   |");         // '0' is ignored
    EXPECT_EQ(format("{:d} {:#x} {:c}", 'a', 'a', 97), "97 0x61 a");
    EXPECT_EQ(format("{:d}", '\xFF'), "255");
}

TEST(format, pointer)
{
    int* const null = nullptr;
    EXPECT_EQ(format("{} {}", null, nullptr), "0x0 0x0");
    const void* const p = reinterpret_cast<const void*>(0x1234);
    EXPECT_EQ(format("{} {:p} {:>8} {:<8}|", p, p, p, p),
        "0x1234 0x1234   0x1234 0x1234  |");
}


////////////////////////////////////////////////////////////////////////////////
TEST(format, shortest)
{
    // without type and precision: it is the same as "out << v".
    EXPECT_EQ(format("{} {} {}", 1.0, 0.1, 0.1f), "1 0.1 0.1");
    EXPECT_EQ(format("{} {}", 1e30, -1.5e-10), "1E30 -0.00000000015");
    EXPECT_EQ(format("{} {} {}", INFINITY, -INFINITY, NAN),
        "Infinity -Infinity NaN");
    EXPECT_EQ(format("{:8}|{:<8}|{:^8}|{:08}|{:+}|{: }", 1.5, 1.5, 1.5, -1.5,
        1.5, 1.5), "     1.5|1.5     |  1.5   |-00001.5|+1.5| 1.5");
    EXPECT_EQ(format("{:#} {:#} {:#}", 1.0, 1.5, 1e30), "1.0 1.5 1E30");
    EXPECT_EQ(format("{:010}|{:+}", NAN, NAN), "       NaN|NaN");
}

TEST(format, precision)
{
    // with type or precision: it is the same as printf.
    EXPECT_EQ(format("{:.2f} {:.0f} {:.0f}", 3.14159, 0.5, 1.5), "3.14 0 2");
    EXPECT_EQ(format("{:f} {:e} {:g}", 392.65, 392.65, 392.65),
        "392.650000 3.926500e+02 392.65");
    EXPECT_EQ(format("{:.3} {:.3} {:.3}", 1.0, 1234.5, 0.00001),
        "1 1.23e+03 1e-05");
    EXPECT_EQ(format("{:.1f}", 0.25), "0.2");           // half to even
    EXPECT_EQ(format("{:.20f}", 0.1), "0.10000000000000000555");
    EXPECT_EQ(format("{:.2f}", 0.1f), "0.10");
    EXPECT_EQ(format("{:#.0f} {:#.3g} {:#g}", 1.0, 1.0, 0.0),
        "1. 1.00 0.00000");
    EXPECT_EQ(format("{:E} {:G} {:F}", 1e-10, 1e-10, INFINITY),
        "1.000000E-10 1E-10 INF");
    EXPECT_EQ(format("{:.2e} {:.2e}", 1e100, 5e-324), "1.00e+100 4.94e-324");
    EXPECT_EQ(format("{:+08.2f} {:08.2f}", 1.5, -INFINITY),
        "+0001.50     -inf");
    EXPECT_EQ(format("{:.0f}", 1e22), "10000000000000000000000");
}

TEST(format, dynamic)
{
    EXPECT_EQ(format("{:{}}|{:.{}f}|{:{}.{}f}", 1, 4, 3.14159, 2, 2.5, 6, 2),
        "   1|3.14|  2.50");
    EXPECT_EQ(format("{0:{1}.{2}}", "abcdef", 5, 2), "ab   ");
}


////////////////////////////////////////////////////////////////////////////////
// {!message} and the rest of the format.
TEST(format, error)
{
    const std::string spec = "{!invalid format specifier}";
    const std::string text = "{!invalid format string}";
    const std::string none = "{!argument not found}";
    const std::string mixed = "{!manual and automatic index are mixed}";
    const std::string big = "{!number is too big}";
    const std::string integer = "{!width or precision is not integer}";

    EXPECT_EQ(format("a={} b={:q} c", 1, 2), "a=1 b=" + spec + "{:q} c");
    EXPECT_EQ(format("{"), text + "{");
    EXPECT_EQ(format("}"), text + "}");
    EXPECT_EQ(format("a}b"), "a" + text + "}b");
    EXPECT_EQ(format("{0", 1), text + "{0");
    EXPECT_EQ(format("{name}", 1), text + "{name}");
    EXPECT_EQ(format("{}{} tail", 1), "1" + none + "{} tail");
    EXPECT_EQ(format("{5}", 1), none + "{5}");
    EXPECT_EQ(format("{99999999999}", 1), none + "{99999999999}");
    EXPECT_EQ(format("{}{0}", 1), "1" + mixed + "{0}");
    EXPECT_EQ(format("{0}{}", 1), "1" + mixed + "{}");
    EXPECT_EQ(format("{:99999999999}", 1), big + "{:99999999999}");
    EXPECT_EQ(format("{:{}}", 1, -1), big + "{:{}}");
    EXPECT_EQ(format("{:{}}", 1, 1ll << 40), big + "{:{}}");
    EXPECT_EQ(format("{:{}}", 1, 1.0), integer + "{:{}}");

    // the spec must match the type.
    const char* const bad_int[] = {
        "{:s}", "{:f}", "{:.2}", "{:p}", "{:D}", "{:+c}", "{:#c}", "{:05c}",
        "{:{<5}", "{:5 }", "{:5" };
    for (const char* f : bad_int)
    {
        EXPECT_NE(format(f, 42).find("{!"), std::string::npos) << f;
    }
    const char* const bad_text[] = {
        "{:d}", "{:+}", "{:#}", "{:05}", "{:.}", "{:S}" };
    for (const char* f : bad_text)
    {
        EXPECT_EQ(format(f, "text"), spec + f);
    }
    EXPECT_EQ(format("{:+}", 1u), spec + "{:+}");
    EXPECT_EQ(format("{:d}", 1.0), spec + "{:d}");
    EXPECT_EQ(format("{:c}", 256), spec + "{:c}");

    char buff[64];
    eco::string_input out(buff, sizeof(buff));
    const eco::format_arg arg(1);
    EXPECT_TRUE(eco::vformat(out, "{}", eco::format_args(&arg, 1)));
    EXPECT_FALSE(eco::vformat(out, "{:q}", eco::format_args(&arg, 1)));
}

// Any format is safe: the format has no '\0', asan reports a wrong read.
TEST(format, garbage)
{
    const char* const parts[] = { "{", "}", "{{", ":", "0", "1", "{}", "{:",
        ".", "<", "*^", "d", "f", "s", "+", "#", "99", "\xE4", "a" };
    cast_test::random rand(1);
    for (uint64_t i = 0, n = cast_test::scaled(200000); i < n; ++i)
    {
        std::string f;
        for (uint64_t k = rand(10); k > 0; --k)
        {
            f += parts[rand(sizeof(parts) / sizeof(parts[0]))];
        }
        const cast_test::exact_text text(f);
        cast_test::consume(format(text.view(), 42, "text", 1.5).size());
        cast_test::consume(format(text.view()).size());
    }
}


////////////////////////////////////////////////////////////////////////////////
} // namespace
