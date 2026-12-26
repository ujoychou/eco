#pragma once
/*******************************************************************************
@ name
markup_test: the common parts of the xml test and the yml test.

--------------------------------------------------------------------------------
@ [2026-12-25] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include "../cast/cast_test.hpp"


namespace markup_test {
////////////////////////////////////////////////////////////////////////////////
inline std::string str(const eco::string_view& v)
{
    return std::string(v.c_str(), v.size());
}


////////////////////////////////////////////////////////////////////////////////
// Parse all the prefixes of the seeds, and the seeds with random changes. The
// result isn't checked, it is for the sanitizers and the checks in parse().
template<typename parse_t>
inline void fuzz(const std::vector<std::string>& seeds,
    const std::vector<std::string>& tokens, parse_t parse)
{
    for (const std::string& seed : seeds)
    {
        EXPECT_NE(parse(seed).substr(0, 5), "line ") << parse(seed);
        for (size_t i = 0; i < seed.size(); ++i) { parse(seed.substr(0, i)); }
    }
    cast_test::random random(20261225);
    const uint64_t count = cast_test::scaled(100000);
    for (uint64_t i = 0; i < count; ++i)
    {
        std::string text = seeds[random(seeds.size())];
        for (uint64_t n = random(4) + 1; n > 0; --n)
        {
            const size_t pos = random(text.size() + 1);
            switch (random(3))
            {
            case 0: text.insert(pos, tokens[random(tokens.size())]); break;
            case 1: text.erase(pos, random(8) + 1); break;
            case 2: text.insert(pos, text.substr(
                random(text.size() + 1), random(20) + 1)); break;
            }
        }
        parse(text);
        if (::testing::Test::HasFailure())
        {
            ADD_FAILURE() << "text: " << text;
            return;
        }
    }
}
////////////////////////////////////////////////////////////////////////////////
} // namespace markup_test
