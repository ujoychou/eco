/*******************************************************************************
@ name
    test_printf.cpp

@ function
    eco::sprintf: the "%d" style. The cases follow test/printf-test.cc of fmt,
    and random formats are compared with libc and with the vendored zmij.

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include "../cast/cast_test.hpp"
#include "zmij/zmij.h"
#include <eco/format.hpp>
#include <climits>
#include <cmath>


namespace {
////////////////////////////////////////////////////////////////////////////////
template<typename value_t>
inline std::string libc(const char* format, value_t v)
{
    static char buff[4096];
    const int size = snprintf(buff, sizeof(buff), format, v);
    return std::string(buff, static_cast<size_t>(size));
}

#define EXPECT_PRINTF(want, format, v) \
    EXPECT_EQ(eco::sprintf(format, v), want); \
    EXPECT_EQ(eco::sprintf(format, v), libc(format, v))


////////////////////////////////////////////////////////////////////////////////
TEST(printf, text)
{
    EXPECT_EQ(eco::sprintf("test"), "test");
    EXPECT_EQ(eco::sprintf(""), "");
    EXPECT_EQ(eco::sprintf("%%"), "%");
    EXPECT_EQ(eco::sprintf("before %% after %%"), "before % after %");
    EXPECT_EQ(eco::sprintf("%%%s%%", "x"), "%x%");
}

TEST(printf, index)
{
    EXPECT_EQ(eco::sprintf("%1$d", 42), "42");
    EXPECT_EQ(eco::sprintf("%3$s %1$s", "a", "b", "c"), "c a");
    EXPECT_EQ(eco::sprintf("%1$s%2$s%1$s", "abra", "cad"), "abracadabra");
    EXPECT_EQ(eco::sprintf("%2$*1$d", 5, 42), "   42");
    EXPECT_EQ(eco::sprintf("%2$*1$d", -5, 42), "42   ");
    EXPECT_EQ(eco::sprintf("%2$.*1$d", 5, 42), "00042");
    EXPECT_EQ(eco::sprintf("%3$*1$.*2$s", 7, 2, "abcdef"), "     ab");
    EXPECT_EQ(eco::sprintf("%6$-*5$.*4$f%3$s%2$s%1$s", "", "", "", 7, 4, 100.44),
        "100.4400000");
}

TEST(printf, flags)
{
    EXPECT_PRINTF("00042", "%05d", 42);
    EXPECT_PRINTF("-004.2", "%06g", -4.2);
    EXPECT_PRINTF("+00042", "%00+6d", 42);
    EXPECT_PRINTF("   42", "%05.d", 42);
    EXPECT_PRINTF(" 0042", "%05.4d", 42);
    EXPECT_PRINTF("+42", "%+ d", 42);
    EXPECT_PRINTF("+42", "% +d", 42);
    EXPECT_PRINTF("42", "%+u", 42u);
    EXPECT_PRINTF("0x002a", "%+#06x", 0x2au);
    EXPECT_PRINTF("7    ", "%-05d", 7);
    EXPECT_PRINTF("a    ", "%-5c", 'a');
    EXPECT_PRINTF("042", "%#o", 042u);
    EXPECT_PRINTF("0", "%#o", 0u);
    EXPECT_PRINTF("0", "%#x", 0u);
    EXPECT_PRINTF("0X42", "%#X", 0x42u);
    EXPECT_PRINTF("-42.0000", "%#g", -42.0);
    EXPECT_PRINTF("00042", "%#.5o", 042u);
    EXPECT_PRINTF("0x00042   ", "%-#10.5x", 0x42u);
    EXPECT_EQ(eco::sprintf("%05c", 'x'), "    x");
    EXPECT_EQ(eco::sprintf("%05s", "x"), "    x");
}

TEST(printf, zero_precision)
{
    EXPECT_PRINTF("", "%.0d", 0);
    EXPECT_PRINTF("", "%.d", 0);
    EXPECT_PRINTF("", "%#.0x", 0u);
    EXPECT_PRINTF("0", "%#.0o", 0u);
    EXPECT_PRINTF("+", "%+.0d", 0);
    EXPECT_PRINTF("     ", "%05.0d", 0);
    EXPECT_PRINTF("0    ", "%#-5.0o", 0u);
    EXPECT_PRINTF("0", "%.1d", 0);
}

TEST(printf, dynamic)
{
    EXPECT_EQ(eco::sprintf("%*d|%*d", 5, 42, -5, 42), "   42|42   ");
    EXPECT_EQ(eco::sprintf("%.*d %.*d %.*f", 5, 42, -5, 42, 1, 1.25), "00042 42 1.2");
    EXPECT_EQ(eco::sprintf("%-*.*s|", 5, 2, "abc"), "ab   |");
}

TEST(printf, string)
{
    EXPECT_EQ(eco::sprintf("%s %s", "abc", std::string("def")), "abc def");
    EXPECT_EQ(eco::sprintf("%5s|%-5s|%.2s", "abc", "abc", "abc"), "  abc|abc  |ab");
    const char* const null = nullptr;
    EXPECT_EQ(eco::sprintf("%s %.3s %8s", null, null, null), "(null) (nu   (null)");
    // the size is counted in bytes.
    EXPECT_EQ(eco::sprintf("%3s", "\xC3\xA9"), " \xC3\xA9");
    // no '\0': don't read behind the precision.
    const cast_test::exact_text text("Hell");
    EXPECT_EQ(eco::sprintf("%.4s", text.data()), "Hell");
    EXPECT_EQ(eco::sprintf("%s", text.view()), "Hell");
}

TEST(printf, pointer)
{
    const void* const p = reinterpret_cast<const void*>(0x1234);
    EXPECT_PRINTF("0x1234", "%p", p);
    EXPECT_PRINTF("    0x1234", "%10p", p);
    EXPECT_PRINTF("0x1234    ", "%-10p", p);
    const char* const s = "text";
    EXPECT_EQ(eco::sprintf("%p", s), libc("%p", static_cast<const void*>(s)));
}

TEST(printf, length)
{
    EXPECT_EQ(eco::sprintf("%hhd %hd", 511, 65535), "-1 -1");
    EXPECT_EQ(eco::sprintf("%hhu %hx", -1, -1), "255 ffff");
    EXPECT_EQ(eco::sprintf("%ld %lld", LONG_MAX, LLONG_MIN),
        "9223372036854775807 -9223372036854775808");
    EXPECT_EQ(eco::sprintf("%jd %zu %td %Lf", 1ll, size_t(2), ptrdiff_t(3), 0.5),
        "1 2 3 0.500000");
    // the real type of the argument is known.
    EXPECT_EQ(eco::sprintf("%d %u %x", LLONG_MAX, ULLONG_MAX, 1ull << 40),
        "9223372036854775807 18446744073709551615 10000000000");
    EXPECT_EQ(eco::sprintf("%d %d %x", true, 'a', -1), "1 97 ffffffff");
}


////////////////////////////////////////////////////////////////////////////////
TEST(printf, error)
{
    const std::string spec = "{!invalid format specifier}";
    const std::string text = "{!invalid format string}";
    const std::string none = "{!argument not found}";
    const std::string mixed = "{!manual and automatic index are mixed}";
    const std::string big = "{!number is too big}";

    EXPECT_EQ(eco::sprintf("a=%d b=%q c", 1, 2), "a=1 b=" + spec + "%q c");
    EXPECT_EQ(eco::sprintf("%", 1), text + "%");
    EXPECT_EQ(eco::sprintf("%5l", 1), text + "%5l");
    EXPECT_EQ(eco::sprintf("%d"), none + "%d");
    EXPECT_EQ(eco::sprintf("%0$d", 1), none + "%0$d");
    EXPECT_EQ(eco::sprintf("%2$d", 1), none + "%2$d");
    EXPECT_EQ(eco::sprintf("%1$d%d", 1), "1" + mixed + "%d");
    EXPECT_EQ(eco::sprintf("%d%1$d", 1), "1" + mixed + "%1$d");
    EXPECT_EQ(eco::sprintf("%99999999999d", 1), big + "%99999999999d");
    EXPECT_EQ(eco::sprintf("%.99999999999f", 1.0), big + "%.99999999999f");
    EXPECT_EQ(eco::sprintf("%*d", INT_MIN, 1), big + "%*d");
    EXPECT_EQ(eco::sprintf("%*d", 1.0, 1),
        "{!width or precision is not integer}%*d");
    EXPECT_EQ(eco::sprintf("%5-5d", 1), spec + "%5-5d");
    // the type doesn't match the argument.
    EXPECT_EQ(eco::sprintf("%s", 1), spec + "%s");
    EXPECT_EQ(eco::sprintf("%d", 1.0), spec + "%d");
    EXPECT_EQ(eco::sprintf("%f", 1), spec + "%f");
    EXPECT_EQ(eco::sprintf("%d", "x"), spec + "%d");
    EXPECT_EQ(eco::sprintf("%n", 1), spec + "%n");
}


////////////////////////////////////////////////////////////////////////////////
// All kinds of numbers: random bits, short decimals, exact ties, subnormal...
class random_double
{
public:
    inline explicit random_double(uint64_t seed) : m_rand(seed) {}

    inline double operator()()
    {
        double v = 0;
        switch (m_rand(7))
        {
        case 0: case 1: v = cast_test::double_of(m_rand()); break;
        case 2: v = static_cast<double>(m_rand(1000000)) / 64; break;
        case 3: v = cast_test::double_of(m_rand.bits()); break;
        case 4: v = (static_cast<double>(m_rand(1000)) + 0.5)
            * std::pow(10.0, static_cast<double>(m_rand(40)) - 20); break;
        case 5: v = std::pow(10.0, static_cast<double>(m_rand(617)) - 308); break;
        case 6: v = static_cast<double>(m_rand.bits()); break;
        }
        // the sign of nan isn't the same in all the libraries.
        return std::isnan(v) ? 0.0 : v;
    }

    cast_test::random m_rand;
};

static std::string random_flags(cast_test::random& rand)
{
    std::string text = "%";
    for (uint64_t k = rand(4); k > 0; --k) { text += "-+ #0"[rand(5)]; }
    if (rand(2)) { text += std::to_string(1 + rand(40)); }
    return text;
}

TEST(printf, oracle_double)
{
    random_double value(11);
    cast_test::random& rand = value.m_rand;
    cast_test::mismatch bad;
    for (uint64_t i = 0, n = cast_test::scaled(500000); i < n; ++i)
    {
        std::string f = random_flags(rand);
        if (rand(8))
        {
            f += "." + std::to_string(rand(rand(4) ? 25 : 1100));
        }
        f += "eEfFgG"[rand(6)];
        const double v = value();
        const std::string got = eco::sprintf(f.c_str(), v);
        const std::string want = libc(f.c_str(), v);
        if (got != want)
        {
            bad.add() << f << " eco=" << got << " libc=" << want;
        }
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}

TEST(printf, oracle_zmij)
{
    random_double value(12);
    cast_test::random& rand = value.m_rand;
    cast_test::mismatch bad;
    char buff[2048];
    for (uint64_t i = 0, n = cast_test::scaled(500000); i < n; ++i)
    {
        const int prec = static_cast<int>(rand(rand(8) ? 20 : 800));
        const double v = value();
        const bool fixed = rand(2) != 0;
        char* const end = fixed
            ? zmij::write_fixed(buff, sizeof(buff), v, prec)
            : zmij::write_scientific(buff, sizeof(buff), v, prec);
        const std::string want(buff, end);
        const std::string got = eco::sprintf(fixed ? "%.*f" : "%.*e", prec, v);
        if (got != want)
        {
            bad.add() << prec << " eco=" << got << " zmij=" << want;
        }
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}

TEST(printf, oracle_integer)
{
    cast_test::random rand(13);
    cast_test::mismatch bad;
    for (uint64_t i = 0, n = cast_test::scaled(500000); i < n; ++i)
    {
        std::string f = random_flags(rand);
        if (rand(2)) { f += "." + std::to_string(rand(30)); }
        const char type = "dixXou"[rand(6)];
        const uint64_t v = rand.bits();
        std::string got;
        std::string want;
        switch (rand(4))
        {
        case 0:
            f = f + type;
            got = eco::sprintf(f.c_str(), static_cast<int>(v));
            want = libc(f.c_str(), static_cast<int>(v));
            break;
        case 1:
            f = f + "hh" + type;
            got = eco::sprintf(f.c_str(), static_cast<int>(v));
            want = libc(f.c_str(), static_cast<int>(v));
            break;
        case 2:
            f = f + "h" + type;
            got = eco::sprintf(f.c_str(), static_cast<int>(v));
            want = libc(f.c_str(), static_cast<int>(v));
            break;
        case 3:
            f = f + "ll" + type;
            got = eco::sprintf(f.c_str(), static_cast<long long>(v));
            want = libc(f.c_str(), static_cast<long long>(v));
            break;
        }
        if (got != want)
        {
            bad.add() << f << " eco=" << got << " libc=" << want;
        }
    }
    EXPECT_EQ(bad.count, 0u) << bad.details.str();
}

// Any format is safe: the format has no '\0', asan reports a wrong read.
TEST(printf, garbage)
{
    const char* const parts[] = { "%", "%%", "$", "*", "0", "1", "2", ".", "d",
        "s", "f", "-", "#", "l", "h", "%d", "%1$", "99", "a" };
    cast_test::random rand(2);
    for (uint64_t i = 0, n = cast_test::scaled(200000); i < n; ++i)
    {
        std::string f;
        for (uint64_t k = rand(10); k > 0; --k)
        {
            f += parts[rand(sizeof(parts) / sizeof(parts[0]))];
        }
        const cast_test::exact_text text(f);
        cast_test::consume(eco::sprintf(text.view(), 42, "text", 1.5).size());
        cast_test::consume(eco::sprintf(text.view()).size());
    }
}


////////////////////////////////////////////////////////////////////////////////
} // namespace
