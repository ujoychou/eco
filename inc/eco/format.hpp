#pragma once
/*******************************************************************************
@ name
    format.hpp

@ function
    "{}" style: eco::format_to, eco::format.
    "%d" style: eco::printf_to, eco::sprintf.

@ note
    It is header only. The syntax is in <eco/format/arg.hpp>: eco::vformat and
    eco::vprintf.

        char buff[64];
        eco::string_input out(buff, sizeof(buff));
        out.format("{:>6.2f}|{}", 3.14159, "pi");       // "  3.14|pi"
        std::string s = eco::format("{:#x}", 255);      // "0xff"
        std::string s = eco::sprintf("%05d", 42);       // "00042"

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/string/string_input.hpp>
#include <eco/string/format.hpp>


eco_namespace(eco);
////////////////////////////////////////////////////////////////////////////////
// append to any object with append(const char*, size), exp: std::string.
template<typename output_t, typename... args_t>
inline void format_to(output_t& output,
    const eco::string_view& format, const args_t&... args)
{
    eco::format_output<output_t> out(output);
    out.format(format, args...);
    out.flush();
}
template<typename output_t, typename... args_t>
inline void printf_to(output_t& output,
    const eco::string_view& format, const args_t&... args)
{
    eco::format_output<output_t> out(output);
    out.printf(format, args...);
    out.flush();
}


////////////////////////////////////////////////////////////////////////////////
template<typename... args_t>
inline std::string format(
    const eco::string_view& format, const args_t&... args)
{
    std::string text;
    eco::format_to(text, format, args...);
    return text;
}
template<typename... args_t>
inline std::string sprintf(
    const eco::string_view& format, const args_t&... args)
{
    std::string text;
    eco::printf_to(text, format, args...);
    return text;
}


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco);
