/*******************************************************************************
@ name
    perf_cast.cpp

@ function
    Performance comparison of the cast: eco against libc, the standard
    library, and the code that the algorithms come from (test/3rd: ryu, zmij,
    ryu_64 and fast_float).
    integer_to_string : std::to_chars, snprintf, std::to_string.
    string_to_integer : std::from_chars, strtoll.
    double_to_string  : upstream zmij, upstream ryu d2s/f2s, ryu_64 Dtoa,
                        snprintf.
    ryu_core          : upstream ryu d2d/f2d (the cost of the migration), and
                        the kernel zmij against upstream zmij.
    string_to_double  : fast_float, strtod, ryu_64 Strtod.

@ note
    The tests print "ns per number" (the best of several rounds), and they
    only fail if the results of the competitors are different: time depends
    on the machine, a test must not fail because the machine is busy.
    Build with optimization (-O2) to get meaningful numbers.

--------------------------------------------------------------------------------
@ [2026-11-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/cast/cast_integer.hpp>
#include <eco/cast/cast_double.hpp>
#include <eco/cast/cast_double_ryu.hpp>
#include <eco/cast/cast_double_zmij.hpp>
#include <charconv>
#include <cinttypes>
#include <cmath>
#include "../perf_test.hpp"
#include "fast_float/fast_float.h"
#include "ryu/ryu_ref.h"
#include "ryu_64/ryu_64.h"
#include "zmij/zmij.h"

using perf_test::consume;
using perf_test::measure;
using perf_test::report;


////////////////////////////////////////////////////////////////////////////////
class cast_perf : public ::testing::Test
{
public:
    enum { count = 20000, passes = 5 };

    static void SetUpTestSuite()
    {
#if !defined(__OPTIMIZE__) && !defined(NDEBUG)
        printf("[ PERF ] built without optimization: "
            "the numbers are meaningless.\n");
#endif
    }

    // time of fn(item) for every item of the data: ns per item.
    template<typename data_t, typename fn_t>
    static double run(const data_t& data, fn_t fn)
    {
        return measure(data.size() * passes, [&data, &fn]()
        {
            uint64_t sum = 0;
            for (int pass = 0; pass < passes; ++pass)
            {
                for (const auto& item : data)
                {
                    sum += fn(item);
                }
            }
            consume(sum);
        });
    }

    // the sum of fn(item): the competitors must give the same results.
    template<typename data_t, typename fn_t>
    static uint64_t sum(const data_t& data, fn_t fn)
    {
        uint64_t sum = 0;
        for (const auto& item : data)
        {
            sum += fn(item);
        }
        return sum;
    }

    static uint64_t bits(double v) { return cast_test::bits_of(v); }
    static uint64_t bits(float v)  { return cast_test::bits_of(v); }

public:
    // data sets of integer
    static std::vector<int64_t> integers(int kind)
    {
        cast_test::random rand(61);
        std::vector<int64_t> data;
        for (int i = 0; i < count; ++i)
        {
            switch (kind)
            {
            case 0:     // small: 1 ~ 6 digits, like id and count
                data.push_back(static_cast<int64_t>(
                    rand(1000000) >> rand(20)));
                break;
            case 1:     // mixed: every size, positive and negative
                data.push_back(rand(2) != 0
                    ? static_cast<int64_t>(rand.bits() >> 1)
                    : -static_cast<int64_t>(rand.bits() >> 1));
                break;
            default:    // large: 18 ~ 19 digits
                data.push_back(static_cast<int64_t>(
                    (rand() >> 1) | (int64_t{1} << 60)));
                break;
            }
        }
        return data;
    }

    // data sets of double
    static std::vector<double> doubles(int kind)
    {
        cast_test::random rand(62);
        std::vector<double> data;
        while (data.size() < count)
        {
            double v = 0;
            switch (kind)
            {
            case 0:     // random bits: 17 digits, every exponent
                v = cast_test::double_of(rand());
                break;
            case 1:     // price: 2 digits behind the point
                v = static_cast<double>(rand(100000000)) / 100;
                break;
            case 2:     // integer: 1 ~ 7 digits
                v = static_cast<double>(rand(10000000) >> rand(20));
                break;
            default:    // unit: [0, 1) with 17 digits
                v = static_cast<double>(rand() >> 11) * 0x1p-53;
                break;
            }
            if (std::isfinite(v)) { data.push_back(v); }
        }
        return data;
    }

    static std::vector<float> floats()
    {
        cast_test::random rand(63);
        std::vector<float> data;
        while (data.size() < count)
        {
            const float v = cast_test::float_of(static_cast<uint32_t>(rand()));
            if (std::isfinite(v)) { data.push_back(v); }
        }
        return data;
    }

    template<typename value_t>
    static std::vector<std::string> texts(
        const std::vector<value_t>& data, const char* format)
    {
        std::vector<std::string> list;
        char text[64];
        for (value_t v : data)
        {
            snprintf(text, sizeof(text), format, v);
            list.push_back(text);
        }
        return list;
    }
};


////////////////////////////////////////////////////////////////////////////////
TEST_F(cast_perf, integer_to_string)
{
    const char* const names[] = {
        "int64 small -> text", "int64 mixed -> text", "int64 large -> text" };
    for (int kind = 0; kind < 3; ++kind)
    {
        const std::vector<int64_t> data = integers(kind);
        char buffer[64];
        eco::cast_detail::result r;
        eco::integer_to_string conv;

        const auto eco_cast = [&](int64_t v)
        {
            conv.cast(v, r);
            return r.size() + static_cast<uint8_t>(*r.c_str());
        };
        const auto std_to_chars = [&](int64_t v)
        {
            const char* end = std::to_chars(buffer, buffer + 64, v).ptr;
            return static_cast<size_t>(end - buffer)
                + static_cast<uint8_t>(buffer[0]);
        };
        const auto libc_snprintf = [&](int64_t v)
        {
            const int size = snprintf(buffer, 64, "%" PRId64, v);
            return static_cast<size_t>(size) + static_cast<uint8_t>(buffer[0]);
        };
        const auto std_to_string = [&](int64_t v)
        {
            const std::string text = std::to_string(v);
            return text.size() + static_cast<uint8_t>(text[0]);
        };

        const uint64_t want = sum(data, eco_cast);
        EXPECT_EQ(sum(data, std_to_chars), want);
        EXPECT_EQ(sum(data, libc_snprintf), want);
        EXPECT_EQ(sum(data, std_to_string), want);
        report(names[kind], {
            { "eco", run(data, eco_cast) },
            { "to_chars", run(data, std_to_chars) },
            { "snprintf", run(data, libc_snprintf) },
            { "to_string", run(data, std_to_string) } });
    }

    // base 16
    const std::vector<int64_t> data = integers(1);
    char buffer[64];
    eco::cast_detail::result r;
    eco::integer_to_string conv;
    conv.format(16, 0, ' ');
    const auto eco_cast = [&](int64_t v)
    {
        conv.cast(static_cast<uint64_t>(v), r);
        return r.size() - 2;        // prefix "0X"
    };
    const auto std_to_chars = [&](int64_t v)
    {
        const char* end = std::to_chars(
            buffer, buffer + 64, static_cast<uint64_t>(v), 16).ptr;
        return static_cast<size_t>(end - buffer);
    };
    const auto libc_snprintf = [&](int64_t v)
    {
        return static_cast<size_t>(snprintf(
            buffer, 64, "%" PRIX64, static_cast<uint64_t>(v)));
    };
    const uint64_t want = sum(data, eco_cast);
    EXPECT_EQ(sum(data, std_to_chars), want);
    EXPECT_EQ(sum(data, libc_snprintf), want);
    report("uint64 mixed -> hex", {
        { "eco", run(data, eco_cast) },
        { "to_chars", run(data, std_to_chars) },
        { "snprintf", run(data, libc_snprintf) } });
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(cast_perf, string_to_integer)
{
    const char* const names[] = {
        "text -> int64 small", "text -> int64 mixed", "text -> int64 large" };
    for (int kind = 0; kind < 3; ++kind)
    {
        const std::vector<std::string> data =
            texts(integers(kind), "%" PRId64);

        const auto eco_cast = [](const std::string& text)
        {
            const eco::string_to_integer<int64_t> a(eco::string_view(
                text.c_str(), static_cast<uint32_t>(text.size())), 10);
            return static_cast<uint64_t>(a.value);
        };
        const auto std_from_chars = [](const std::string& text)
        {
            int64_t v = 0;
            std::from_chars(text.c_str(), text.c_str() + text.size(), v);
            return static_cast<uint64_t>(v);
        };
        const auto libc_strtoll = [](const std::string& text)
        {
            return static_cast<uint64_t>(strtoll(text.c_str(), nullptr, 10));
        };

        const uint64_t want = sum(data, eco_cast);
        EXPECT_EQ(sum(data, std_from_chars), want);
        EXPECT_EQ(sum(data, libc_strtoll), want);
        report(names[kind], {
            { "eco", run(data, eco_cast) },
            { "from_chars", run(data, std_from_chars) },
            { "strtoll", run(data, libc_strtoll) } });
    }

    // base 16
    const std::vector<std::string> data = texts(integers(1), "%" PRIx64);
    const auto eco_cast = [](const std::string& text)
    {
        const eco::string_to_integer<uint64_t> a(eco::string_view(
            text.c_str(), static_cast<uint32_t>(text.size())), 16);
        return a.value;
    };
    const auto std_from_chars = [](const std::string& text)
    {
        uint64_t v = 0;
        std::from_chars(text.c_str(), text.c_str() + text.size(), v, 16);
        return v;
    };
    const auto libc_strtoull = [](const std::string& text)
    {
        return static_cast<uint64_t>(strtoull(text.c_str(), nullptr, 16));
    };
    const uint64_t want = sum(data, eco_cast);
    EXPECT_EQ(sum(data, std_from_chars), want);
    EXPECT_EQ(sum(data, libc_strtoull), want);
    report("hex -> uint64 mixed", {
        { "eco", run(data, eco_cast) },
        { "from_chars", run(data, std_from_chars) },
        { "strtoull", run(data, libc_strtoull) } });
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(cast_perf, double_to_string)
{
    const char* const names[] = { "double random -> text",
        "double price -> text", "double integer -> text",
        "double [0,1) -> text" };
    for (int kind = 0; kind < 4; ++kind)
    {
        const std::vector<double> data = doubles(kind);
        char buffer[ryu::DtoaMinBufferLength];
        eco::double_to_string<double> conv_e(eco::double_format::mode_e);
        eco::double_to_string<double> conv_g(eco::double_format::mode_g);

        const auto eco_e = [&](double v)
        {
            return static_cast<size_t>(conv_e.cast(v).size());
        };
        const auto eco_g = [&](double v)
        {
            return static_cast<size_t>(conv_g.cast(v).size());
        };
        const auto upstream = [&](double v)
        {
            return static_cast<size_t>(d2s_buffered_n(v, buffer));
        };
        const auto zmij_write = [&](double v)
        {
            return static_cast<size_t>(
                zmij::write(buffer, sizeof(buffer), v) - buffer);
        };
        const auto ryu_64 = [&](double v)
        {
            return static_cast<size_t>(ryu::Dtoa(buffer, v) - buffer);
        };
        const auto libc_snprintf = [&](double v)
        {
            return static_cast<size_t>(snprintf(buffer, 64, "%.17g", v));
        };

        // the scientific text of eco is the text of upstream ryu.
        EXPECT_EQ(sum(data, upstream), sum(data, eco_e));
        // every text gives the number back.
        for (double v : data)
        {
            ASSERT_EQ(strtod(conv_g.cast(v).c_str(), nullptr), v);
            *ryu::Dtoa(buffer, v) = '\0';
            ASSERT_EQ(strtod(buffer, nullptr), v);
        }
        report(names[kind], {
            { "eco", run(data, eco_e) },
            { "eco mode_g", run(data, eco_g) },
            { "zmij", run(data, zmij_write) },
            { "ryu", run(data, upstream) },
            { "ryu_64", run(data, ryu_64) },
            { "snprintf", run(data, libc_snprintf) } });
    }

    // float
    const std::vector<float> data = floats();
    char buffer[64];
    eco::double_to_string<float> conv_e(eco::double_format::mode_e);
    eco::double_to_string<float> conv_g(eco::double_format::mode_g);
    const auto eco_e = [&](float v)
    {
        return static_cast<size_t>(conv_e.cast(v).size());
    };
    const auto eco_g = [&](float v)
    {
        return static_cast<size_t>(conv_g.cast(v).size());
    };
    const auto upstream = [&](float v)
    {
        return static_cast<size_t>(f2s_buffered_n(v, buffer));
    };
    const auto zmij_write = [&](float v)
    {
        return static_cast<size_t>(
            zmij::write(buffer, sizeof(buffer), v) - buffer);
    };
    const auto libc_snprintf = [&](float v)
    {
        return static_cast<size_t>(
            snprintf(buffer, 64, "%.9g", static_cast<double>(v)));
    };
    EXPECT_EQ(sum(data, upstream), sum(data, eco_e));
    report("float random -> text", {
        { "eco", run(data, eco_e) },
        { "eco mode_g", run(data, eco_g) },
        { "zmij", run(data, zmij_write) },
        { "ryu", run(data, upstream) },
        { "snprintf", run(data, libc_snprintf) } });
}


////////////////////////////////////////////////////////////////////////////////
// the kernel of the shortest digits: the migrated code against upstream.
TEST_F(cast_perf, ryu_core)
{
    using eco::ryu_detail::double_to_decimal;
    using eco::ryu_detail::float_to_decimal;
    const char* const names[] = { "d2d random", "d2d price", "d2d integer",
        "d2d [0,1)" };
    for (int kind = 0; kind < 4; ++kind)
    {
        std::vector<uint64_t> data;
        for (double v : doubles(kind))
        {
            if (v != 0) { data.push_back(bits(v)); }
        }
        const uint64_t mask = (uint64_t{1} << 52) - 1;
        const auto eco_d2d = [mask](uint64_t b)
        {
            const double_to_decimal::result r = double_to_decimal::d2d(
                b & mask, static_cast<uint32_t>(b >> 52) & 0x7FF);
            return r.mantissa + static_cast<uint64_t>(r.exponent);
        };
        const auto upstream = [mask](uint64_t b)
        {
            uint64_t mantissa = 0;
            int32_t exponent = 0;
            ryu_ref_d2d(b & mask, static_cast<uint32_t>(b >> 52) & 0x7FF,
                &mantissa, &exponent);
            return mantissa + static_cast<uint64_t>(exponent);
        };
        const auto eco_zmij = [](uint64_t b)
        {
            const auto r = eco::zmij_detail::float_to_decimal<double>::cast(
                cast_test::double_of(b));
            return r.mantissa + static_cast<uint64_t>(r.exponent);
        };
        const auto upstream_zmij = [](uint64_t b)
        {
            const auto r = zmij::detail::to_decimal(cast_test::double_of(b));
            return static_cast<uint64_t>(r.sig)
                + static_cast<uint64_t>(r.exp);
        };
        EXPECT_EQ(sum(data, upstream), sum(data, eco_d2d));
        EXPECT_EQ(sum(data, upstream_zmij), sum(data, eco_zmij));
        report(names[kind], {
            { "eco ryu", run(data, eco_d2d) },
            { "ryu", run(data, upstream) },
            { "eco zmij", run(data, eco_zmij) },
            { "zmij", run(data, upstream_zmij) } });
    }

    std::vector<uint32_t> data;
    for (float v : floats())
    {
        if (v != 0) { data.push_back(cast_test::bits_of(v)); }
    }
    const auto eco_f2d = [](uint32_t b)
    {
        const float_to_decimal::result r = float_to_decimal::f2d(
            b & 0x7FFFFF, (b >> 23) & 0xFF);
        return r.mantissa + static_cast<uint32_t>(r.exponent);
    };
    const auto upstream = [](uint32_t b)
    {
        uint32_t mantissa = 0;
        int32_t exponent = 0;
        ryu_ref_f2d(b & 0x7FFFFF, (b >> 23) & 0xFF, &mantissa, &exponent);
        return mantissa + static_cast<uint32_t>(exponent);
    };
    const auto eco_zmij = [](uint32_t b)
    {
        const auto r = eco::zmij_detail::float_to_decimal<float>::cast(
            cast_test::float_of(b));
        return r.mantissa + static_cast<uint64_t>(r.exponent);
    };
    const auto upstream_zmij = [](uint32_t b)
    {
        const auto r = zmij::detail::to_decimal(cast_test::float_of(b));
        return static_cast<uint64_t>(r.sig) + static_cast<uint64_t>(r.exp);
    };
    EXPECT_EQ(sum(data, upstream), sum(data, eco_f2d));
    EXPECT_EQ(sum(data, upstream_zmij), sum(data, eco_zmij));
    report("f2d random", {
        { "eco ryu", run(data, eco_f2d) },
        { "ryu", run(data, upstream) },
        { "eco zmij", run(data, eco_zmij) },
        { "zmij", run(data, upstream_zmij) } });
}


////////////////////////////////////////////////////////////////////////////////
TEST_F(cast_perf, string_to_double)
{
    struct set_t
    {
        const char* name;
        int kind;
        const char* format;
    };
    const set_t sets[] = {
        { "text %.17g -> double random", 0, "%.17g" },
        { "text %.6e -> double random", 0, "%.6e" },
        { "text %.2f -> double price", 1, "%.2f" },
        { "text %.0f -> double integer", 2, "%.0f" },
        { "text %.17g -> double [0,1)", 3, "%.17g" } };
    for (const set_t& set : sets)
    {
        const std::vector<std::string> data = texts(doubles(set.kind), set.format);

        const auto eco_cast = [](const std::string& text)
        {
            const eco::string_to_double<double> a(eco::string_view(
                text.c_str(), static_cast<uint32_t>(text.size())));
            return bits(a.value);
        };
        const auto fastfloat = [](const std::string& text)
        {
            double v = 0;
            fast_float::from_chars(text.c_str(), text.c_str() + text.size(), v);
            return bits(v);
        };
        const auto libc_strtod = [](const std::string& text)
        {
            return bits(strtod(text.c_str(), nullptr));
        };
        const auto ryu_64 = [](const std::string& text)
        {
            double v = 0;
            ryu::Strtod(text.c_str(), text.c_str() + text.size(), v);
            return bits(v);
        };

        const uint64_t want = sum(data, libc_strtod);
        EXPECT_EQ(sum(data, eco_cast), want);
        EXPECT_EQ(sum(data, fastfloat), want);
        // ryu_64 only casts the text of 17 digits at most.
        const bool ryu_ok = (sum(data, ryu_64) == want);
        std::vector<std::pair<const char*, double> > columns = {
            { "eco", run(data, eco_cast) },
            { "fast_float", run(data, fastfloat) },
            { "strtod", run(data, libc_strtod) } };
        if (ryu_ok)
        {
            columns.push_back({ "ryu_64", run(data, ryu_64) });
        }
        report(set.name, columns);
    }

    // the shortest text of eco::double_to_string, and float.
    {
        std::vector<std::string> data;
        eco::double_to_string<double> conv(eco::double_format::mode_g);
        for (double v : doubles(0))
        {
            data.push_back(conv.cast(v).c_str());
        }
        const auto eco_cast = [](const std::string& text)
        {
            const eco::string_to_double<double> a(eco::string_view(
                text.c_str(), static_cast<uint32_t>(text.size())));
            return bits(a.value);
        };
        const auto fastfloat = [](const std::string& text)
        {
            double v = 0;
            fast_float::from_chars(text.c_str(), text.c_str() + text.size(), v);
            return bits(v);
        };
        const auto libc_strtod = [](const std::string& text)
        {
            return bits(strtod(text.c_str(), nullptr));
        };
        const uint64_t want = sum(data, libc_strtod);
        EXPECT_EQ(sum(data, eco_cast), want);
        EXPECT_EQ(sum(data, fastfloat), want);
        report("text shortest -> double", {
            { "eco", run(data, eco_cast) },
            { "fast_float", run(data, fastfloat) },
            { "strtod", run(data, libc_strtod) } });
    }
    {
        std::vector<std::string> data;
        char text[64];
        for (float v : floats())
        {
            snprintf(text, sizeof(text), "%.9g", static_cast<double>(v));
            data.push_back(text);
        }
        const auto eco_cast = [](const std::string& text)
        {
            const eco::string_to_double<float> a(eco::string_view(
                text.c_str(), static_cast<uint32_t>(text.size())));
            return bits(a.value);
        };
        const auto fastfloat = [](const std::string& text)
        {
            float v = 0;
            fast_float::from_chars(text.c_str(), text.c_str() + text.size(), v);
            return bits(v);
        };
        const auto libc_strtof = [](const std::string& text)
        {
            return bits(strtof(text.c_str(), nullptr));
        };
        const uint64_t want = sum(data, libc_strtof);
        EXPECT_EQ(sum(data, eco_cast), want);
        EXPECT_EQ(sum(data, fastfloat), want);
        report("text %.9g -> float random", {
            { "eco", run(data, eco_cast) },
            { "fast_float", run(data, fastfloat) },
            { "strtof", run(data, libc_strtof) } });
    }
}
