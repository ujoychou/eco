/*******************************************************************************
@ name
    perf_format.cpp

@ function
    Performance comparison of eco::format and eco::sprintf against upstream fmt
    (test/3rd/fmt) and snprintf. FMT_COMPILE isn't compared: eco has no such
    feature, all the formats are parsed at run time.

    to_buffer: to a char array with a limited size.
               eco::string_input | fmt::format_to_n | snprintf
    to_string: a new std::string.
               eco::format       | fmt::format
    printf   : a new std::string, snprintf writes to a char array.
               eco::sprintf      | fmt::sprintf     | snprintf

@ note
    The tests print "ns per call" (the best of the rounds), and they only fail
    if the texts of eco and fmt are different.

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include "../perf_test.hpp"
#include <eco/format.hpp>
#include <eco/string.hpp>
#include <fmt/format.h>
#include <fmt/printf.h>
#include <cmath>


namespace {
////////////////////////////////////////////////////////////////////////////////
struct item
{
    int         id;         // 1 ~ 6 digits
    int64_t     large;      // 18 ~ 19 digits
    double      price;      // 3 digits behind the point
    double      bits;       // random bits: 17 digits, every exponent
    std::string name;       // 4 ~ 19 chars
};

class perf_format : public ::testing::Test
{
public:
    enum { count = 4096, rounds = 25, size = 512 };

    static const std::vector<item>& items()
    {
        static const std::vector<item> data = []()
        {
            cast_test::random rand(31);
            std::vector<item> list;
            while (list.size() < count)
            {
                item v;
                v.id = static_cast<int>(rand(1000000) >> rand(20));
                v.large = static_cast<int64_t>(
                    (rand() >> 1) | (uint64_t{1} << 60));
                v.price = static_cast<double>(rand(100000000)) / 1000;
                v.bits = cast_test::double_of(rand());
                v.name = std::string(4 + rand(16), 'n');
                if (std::isfinite(v.bits)) { list.push_back(v); }
            }
            return list;
        }();
        return data;
    }

    // fn(item) returns the size of the text.
    template<typename fn_t>
    static double run(const fn_t& fn)
    {
        const std::vector<item>& data = items();
        return perf_test::measure(data.size(), [&]()
        {
            uint64_t sum = 0;
            for (const item& v : data) { sum += fn(v); }
            perf_test::consume(sum);
        }, rounds);
    }

    char eco_text[size];
    char fmt_text[size];
    char c_text[size];
};

// The formats are literals in the calls, like the code of a user.
#define perf_to_buffer(name, same, eco_f, c_f, ...) \
do { \
    const auto eco_fn = [&](const item& v) -> size_t { \
        eco::string_input out(eco_text, size); \
        out.format(eco_f, __VA_ARGS__); \
        return out.size(); }; \
    const auto fmt_fn = [&](const item& v) -> size_t { \
        return fmt::format_to_n(fmt_text, size, eco_f, __VA_ARGS__).size; }; \
    const auto c_fn = [&](const item& v) -> size_t { \
        return static_cast<size_t>(snprintf(c_text, size, c_f, __VA_ARGS__)); }; \
    for (const item& v : items()) { \
        const size_t n = eco_fn(v); \
        const size_t m = fmt_fn(v); \
        if (same) { \
            ASSERT_EQ(std::string(eco_text, n), std::string(fmt_text, m)); } \
    } \
    perf_test::report(name, { { "eco", run(eco_fn) }, \
        { "fmt", run(fmt_fn) }, { "snprintf", run(c_fn) } }); \
} while (0)

#define perf_to_string(name, eco_f, ...) \
do { \
    for (const item& v : items()) { \
        ASSERT_EQ(eco::format(eco_f, __VA_ARGS__), \
            fmt::format(eco_f, __VA_ARGS__)); } \
    perf_test::report(name, { \
        { "eco", run([](const item& v) { \
            return eco::format(eco_f, __VA_ARGS__).size(); }) }, \
        { "fmt", run([](const item& v) { \
            return fmt::format(eco_f, __VA_ARGS__).size(); }) } }); \
} while (0)

#define perf_printf(name, f, ...) \
do { \
    for (const item& v : items()) { \
        ASSERT_EQ(eco::sprintf(f, __VA_ARGS__), \
            fmt::sprintf(f, __VA_ARGS__)); } \
    perf_test::report(name, { \
        { "eco", run([](const item& v) { \
            return eco::sprintf(f, __VA_ARGS__).size(); }) }, \
        { "fmt", run([](const item& v) { \
            return fmt::sprintf(f, __VA_ARGS__).size(); }) }, \
        { "snprintf", run([&](const item& v) { \
            return static_cast<size_t>( \
                snprintf(c_text, size, f, __VA_ARGS__)); }) } }); \
} while (0)


////////////////////////////////////////////////////////////////////////////////
TEST_F(perf_format, to_buffer)
{
    // integer
    perf_to_buffer("{} int", true, "{}", "%d", v.id);
    perf_to_buffer("{} int64, 19 digits", true, "{}", "%ld", v.large);
    perf_to_buffer("{:08x}", true, "{:08x}", "%08x", v.id);
    perf_to_buffer("{:>12}", true, "{:>12}", "%12d", v.id);
    // text
    perf_to_buffer("{} text", true, "{}", "%s", v.name.c_str());
    perf_to_buffer("{:<20} text", true, "{:<20}", "%-20s", v.name.c_str());
    // double: the shortest text, snprintf has no such format.
    perf_to_buffer("{} price", true, "{}", "%.17g", v.price);
    perf_to_buffer("{} random bits", false, "{}", "%.17g", v.bits);
    // double: precision
    perf_to_buffer("{:.2f} price", true, "{:.2f}", "%.2f", v.price);
    perf_to_buffer("{:.6e} random bits", true, "{:.6e}", "%.6e", v.bits);
    perf_to_buffer("{:g} price", true, "{:g}", "%g", v.price);
    perf_to_buffer("{:.17g} random bits", true, "{:.17g}", "%.17g", v.bits);
    perf_to_buffer("{:.30e} random bits", true, "{:.30e}", "%.30e", v.bits);
    // mixed
    perf_to_buffer("log: 4 fields", true,
        "user={} id={} cost={:.3f}ms size={}",
        "user=%s id=%d cost=%.3fms size=%ld",
        v.name.c_str(), v.id, v.price, v.large);
    perf_to_buffer("10 int fields", true,
        "{},{},{},{},{},{},{},{},{},{}", "%d,%d,%d,%d,%d,%d,%d,%d,%d,%d",
        v.id, v.id, v.id, v.id, v.id, v.id, v.id, v.id, v.id, v.id);
}

TEST_F(perf_format, to_string)
{
    perf_to_string("{} int", "{}", v.id);
    perf_to_string("{} text", "{}", v.name);
    perf_to_string("{:.2f} price", "{:.2f}", v.price);
    perf_to_string("log: 4 fields", "user={} id={} cost={:.3f}ms size={}",
        v.name, v.id, v.price, v.large);
}

TEST_F(perf_format, printf)
{
    perf_printf("%d int", "%d", v.id);
    perf_printf("%08x", "%08x", v.id);
    perf_printf("%s text", "%s", v.name.c_str());
    perf_printf("%.2f price", "%.2f", v.price);
    perf_printf("log: 4 fields", "user=%s id=%d cost=%.3fms size=%ld",
        v.name.c_str(), v.id, v.price, v.large);
}

// append to an eco::string that is reused: eco::format_t.
TEST_F(perf_format, eco_string)
{
    eco::string text;
    perf_test::report("log: 4 fields, eco::string", { { "eco",
        run([&](const item& v) -> size_t
        {
            text.clear();
            text.format("user={} id={} cost={:.3f}ms size={}",
                v.name, v.id, v.price, v.large);
            return text.size();
        }) } });
}


////////////////////////////////////////////////////////////////////////////////
} // namespace
