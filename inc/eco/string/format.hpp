#pragma once
/*******************************************************************************
@ name
    format.hpp

@ function
    eco::format_t: add format() and printf() to a class that has
    append(const char*, size).

@ note
    The text is written by eco::format_output: it has a small buffer on the
    stack, so there is no memory allocation here.

--------------------------------------------------------------------------------
@ [2024-11-14] ujoy created
@ [2026-12-26] ujoy "%" chain is replaced by format(...) and printf(...).

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/string/string_input.hpp>


eco_namespace(eco)
////////////////////////////////////////////////////////////////////////////////
template<typename actual_t>
class format_t
{
public:
    // append the text of "{}" style, see eco::vformat.
    template<typename... args_t>
    inline actual_t& format(
        const eco::string_view& format, const args_t&... args)
    {
        actual_t& actual = static_cast<actual_t&>(*this);
        eco::format_output<actual_t> output(actual);
        output.format(format, args...);
        output.flush();
        return actual;
    }

    // append the text of "%d" style, see eco::vprintf.
    template<typename... args_t>
    inline actual_t& printf(
        const eco::string_view& format, const args_t&... args)
    {
        actual_t& actual = static_cast<actual_t&>(*this);
        eco::format_output<actual_t> output(actual);
        output.printf(format, args...);
        output.flush();
        return actual;
    }
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco)
