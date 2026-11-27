#pragma once
/*******************************************************************************
@ name
    cast_test.hpp

@ function
    Shared helpers of the cast tests (test/unit/cast).

@ note
    The cast tests are built from four kinds of checks:
    1. example    : hand written cases, they also document the behaviour.
    2. structured : every digit count / bit count / exponent / table entry.
    3. oracle     : random cases against an independent implementation (libc,
                    std::to_chars, the vendored ryu and fast_float, or a simple
                    model written in the test).
    4. exhaustive : all the values, they are named "DISABLED_xxx" because they
                    take minutes, run them with:
                    --gtest_also_run_disabled_tests --gtest_filter=*exhaustive*
    The count of the random cases is multiplied by the environment variable
    ECO_TEST_SCALE (default 1).

--------------------------------------------------------------------------------
@ [2026-11-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <gtest/gtest.h>
#include <eco/string/string_view.hpp>
#include <chrono>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <memory>
#include <sstream>
#include <string>
#include <utility>
#include <vector>


namespace cast_test {
////////////////////////////////////////////////////////////////////////////////
// Count of the random cases: count * ECO_TEST_SCALE.
inline uint64_t scaled(uint64_t count)
{
    static const uint64_t scale = []()
    {
        const char* v = getenv("ECO_TEST_SCALE");
        const long long n = (v != nullptr) ? atoll(v) : 1;
        return static_cast<uint64_t>(n > 0 ? n : 1);
    }();
    return count * scale;
}


////////////////////////////////////////////////////////////////////////////////
// Deterministic random number (splitmix64): a failure can be reproduced.
class random
{
public:
    inline explicit random(uint64_t seed) : m_state(seed) {}

    inline uint64_t operator()()
    {
        uint64_t z = (m_state += 0x9E3779B97F4A7C15ull);
        z = (z ^ (z >> 30)) * 0xBF58476D1CE4E5B9ull;
        z = (z ^ (z >> 27)) * 0x94D049BB133111EBull;
        return z ^ (z >> 31);
    }

    // a number in [0, n).
    inline uint64_t operator()(uint64_t n)
    {
        return (*this)() % n;
    }

    // a number with a random count of bits: uniform random numbers are
    // almost always large, this one covers all the sizes evenly.
    inline uint64_t bits()
    {
        return (*this)() >> (*this)(64);
    }

    // n random decimal digits.
    inline std::string digits(size_t n)
    {
        std::string text;
        for (size_t i = 0; i < n; ++i)
        {
            text += static_cast<char>('0' + (*this)(10));
        }
        return text;
    }

private:
    uint64_t m_state;
};


////////////////////////////////////////////////////////////////////////////////
// The memory of a float/double as an integer, and back.
inline uint64_t bits_of(double v)
{
    uint64_t bits = 0;
    memcpy(&bits, &v, sizeof(v));
    return bits;
}
inline uint32_t bits_of(float v)
{
    uint32_t bits = 0;
    memcpy(&bits, &v, sizeof(v));
    return bits;
}
inline double double_of(uint64_t bits)
{
    double v = 0;
    memcpy(&v, &bits, sizeof(v));
    return v;
}
inline float float_of(uint32_t bits)
{
    float v = 0;
    memcpy(&v, &bits, sizeof(v));
    return v;
}


////////////////////////////////////////////////////////////////////////////////
// A text in a heap block of the exact size, without '\0': AddressSanitizer
// reports any read behind the end of the text.
class exact_text
{
public:
    inline explicit exact_text(const std::string& text)
        : m_size(static_cast<uint32_t>(text.size()))
        , m_data(new char[text.size()])
    {
        memcpy(m_data.get(), text.data(), text.size());
    }

    inline const char* data() const { return m_data.get(); }
    inline uint32_t    size() const { return m_size; }

    inline eco::string_view view() const
    {
        return eco::string_view(m_data.get(), m_size);
    }

    // offset of a pointer into the text, -1 if it is null.
    inline long offset(const char* p) const
    {
        return (p == nullptr) ? -1 : static_cast<long>(p - m_data.get());
    }

private:
    uint32_t m_size;
    std::unique_ptr<char[]> m_data;
};


////////////////////////////////////////////////////////////////////////////////
// Count the mismatches of a long loop, and keep the details of the first
// ones: a broken algorithm must not print a million lines.
//     if (a != b) { bad.add() << "value=" << v; }
//     EXPECT_EQ(bad.count, 0u) << bad.details.str();
struct mismatch
{
    uint64_t count = 0;
    std::ostringstream details;

    inline std::ostream& add()
    {
        if (++count <= 8)
        {
            return details << "\n";
        }
        m_ignore.str("");
        return m_ignore;
    }

private:
    std::ostringstream m_ignore;
};


////////////////////////////////////////////////////////////////////////////////
// Performance comparison: the tests only print the numbers, they never fail
// by time, because time depends on the machine and its load.

// keep a result alive, so that the measured code isn't optimized away.
inline void consume(uint64_t v)
{
    static volatile uint64_t sink = 0;
    sink = sink + v;
}

// run() handles `items` items, return the best time of the rounds: ns/item.
template<typename run_t>
inline double measure(size_t items, run_t run, int rounds = 7)
{
    double best = 1e100;
    for (int i = 0; i < rounds; ++i)
    {
        const auto begin = std::chrono::steady_clock::now();
        run();
        const auto end = std::chrono::steady_clock::now();
        const double ns =
            std::chrono::duration<double, std::nano>(end - begin).count();
        if (ns < best) { best = ns; }
    }
    return best / static_cast<double>(items);
}

// print one line: the first column is eco, the others show "time (ratio)".
// [ PERF ] int64 -> text      eco   8.1 | snprintf  61.2 (7.6x) | ...
inline void report(const char* name,
    const std::vector<std::pair<const char*, double> >& columns)
{
    std::string line = "[ PERF ] ";
    char text[96];
    snprintf(text, sizeof(text), "%-28s", name);
    line += text;
    for (size_t i = 0; i < columns.size(); ++i)
    {
        if (i == 0)
        {
            snprintf(text, sizeof(text), "%s %6.1f ns",
                columns[i].first, columns[i].second);
        }
        else
        {
            snprintf(text, sizeof(text), " | %s %6.1f (%.1fx)",
                columns[i].first, columns[i].second,
                columns[i].second / columns[0].second);
        }
        line += text;
    }
    printf("%s\n", line.c_str());
    fflush(stdout);
}
////////////////////////////////////////////////////////////////////////////////
} // namespace cast_test
