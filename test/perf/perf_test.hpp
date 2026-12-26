#pragma once
/*******************************************************************************
@ name
    perf_test.hpp

@ function
    Shared helpers of the performance tests (test/perf).

@ note
    The libraries of the comparison are in test/3rd.

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy created: split from cast_test.hpp.

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include "../unit/cast/cast_test.hpp"
#include <chrono>
#include <utility>


namespace perf_test {
using cast_test::consume;
////////////////////////////////////////////////////////////////////////////////
// Performance comparison: the tests only print the numbers, they never fail
// by time, because time depends on the machine and its load.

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
} // namespace perf_test
