#pragma once
/*******************************************************************************
@ name
    arg.hpp

@ function
    eco::format_arg : one argument of format/printf, its type is erased.
    eco::format_args: a view of all the arguments.
    eco::vformat    : the engine of the "{}" style.
    eco::vprintf    : the engine of the "%d" style.

@ reference
    https://github.com/fmtlib/fmt (core.h).

@ note
    1. The templates only build an array of format_arg, the engines aren't
       templates: a program has one copy of them, however many calls there are.
       They are defined by <eco/string/string_input.hpp>.
    2. An argument refers to the value of the caller, it doesn't own it.
    3. Any other type is formatted by its own operator, it is enough to define:
           eco::string_input& operator<<(eco::string_input&, const type_t&);
    4. "long double" is formatted as double.

@ license
    Derived from https://github.com/fmtlib/fmt, Copyright (c) 2012 - present,
    Victor Zverovich and {fmt} contributors, used under the MIT License, see
    LICENSE-THIRD-PARTY.

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/cast.hpp>
#include <eco/string/string_c.hpp>
#include <eco/string/string_view.hpp>
#include <string>
#include <type_traits>
#if __cplusplus >= 201703L
#include <string_view>
#endif


eco_namespace(eco);
class string_input;
////////////////////////////////////////////////////////////////////////////////
class format_arg
{
public:
    enum type_t : uint8_t
    {
        type_none,
        type_bool,
        type_char,
        type_int32,
        type_uint32,
        type_int64,
        type_uint64,
        type_float,
        type_double,
        type_cstr,          // the size is unknown: '\0' or the precision
        type_str,
        type_pointer,
        type_custom,        // operator<<
    };
    typedef void (*custom_t)(eco::string_input& out, const void* value);

    union
    {
        int64_t     i;      // int32, int64, char
        uint64_t    u;      // uint32, uint64, bool
        float       f;
        double      d;
        const char* s;      // cstr, str
        const void* p;      // pointer, custom
    };
    union
    {
        uint32_t    size;   // str
        custom_t    custom; // custom
    };
    type_t type;

public:
    inline format_arg()              : u(0), size(0), type(type_none) {}
    inline format_arg(bool v)        : u(v), size(0), type(type_bool) {}
    inline format_arg(char v)        : i(v), size(0), type(type_char) {}
    inline format_arg(signed char v) : i(v), size(0), type(type_int32) {}
    inline format_arg(short v)       : i(v), size(0), type(type_int32) {}
    inline format_arg(int v)         : i(v), size(0), type(type_int32) {}
    inline format_arg(long v)        : i(v), size(0)
        , type(sizeof(v) == 4 ? type_int32 : type_int64) {}
    inline format_arg(long long v)   : i(v), size(0), type(type_int64) {}
    inline format_arg(unsigned char v)      : u(v), size(0), type(type_uint32) {}
    inline format_arg(unsigned short v)     : u(v), size(0), type(type_uint32) {}
    inline format_arg(unsigned int v)       : u(v), size(0), type(type_uint32) {}
    inline format_arg(unsigned long v)      : u(v), size(0)
        , type(sizeof(v) == 4 ? type_uint32 : type_uint64) {}
    inline format_arg(unsigned long long v) : u(v), size(0), type(type_uint64) {}
    inline format_arg(float v)       : f(v), size(0), type(type_float) {}
    inline format_arg(double v)      : d(v), size(0), type(type_double) {}
    inline format_arg(long double v)
        : d(static_cast<double>(v)), size(0), type(type_double) {}

    // text
    inline format_arg(const char* v) : s(v), size(0), type(type_cstr) {}
    inline format_arg(const eco::c_str& v)
        : s(v.value()), size(v.size()), type(type_str) {}
    inline format_arg(const eco::string_view& v)
        : s(v.c_str()), size(v.size()), type(type_str) {}
    inline format_arg(const eco::string_c& v)
        : s(v.c_str()), size(v.size()), type(type_str) {}
    inline format_arg(const std::string& v)
        : s(v.data()), size(static_cast<uint32_t>(v.size())), type(type_str) {}
#if __cplusplus >= 201703L
    inline format_arg(const std::string_view& v)
        : s(v.data()), size(static_cast<uint32_t>(v.size())), type(type_str) {}
#endif
    format_arg(const wchar_t*) = delete;

    // pointer
    inline format_arg(const void* v)    : p(v), size(0), type(type_pointer) {}
    inline format_arg(std::nullptr_t)   : p(0), size(0), type(type_pointer) {}
    template<typename func_t, typename std::enable_if<
        std::is_function<func_t>::value, int>::type = 0>
    format_arg(func_t*) = delete;       // or else it is a bool

    // custom
    template<typename value_t>
    struct is_custom
    {
        static const bool is_text =
            std::is_same<value_t, eco::c_str>::value
#if __cplusplus >= 201703L
            || std::is_same<value_t, std::string_view>::value
#endif
            || std::is_base_of<eco::string_view, value_t>::value
            || std::is_base_of<eco::string_c, value_t>::value
            || std::is_base_of<std::string, value_t>::value;
        static const bool is_enum_class = std::is_enum<value_t>::value
            && !std::is_convertible<value_t, int>::value;
        static const bool value = !is_text
            && (std::is_class<value_t>::value || is_enum_class);
    };
    template<typename value_t, typename std::enable_if<
        is_custom<value_t>::value, int>::type = 0>
    inline format_arg(const value_t& v)
        : p(&v), custom(&write_custom<value_t>), type(type_custom) {}

private:
    template<typename value_t>
    static void write_custom(eco::string_input& out, const void* value)
    {
        out << *static_cast<const value_t*>(value);
    }
};


////////////////////////////////////////////////////////////////////////////////
class format_args
{
public:
    inline format_args(const format_arg* list, uint32_t size)
        : m_list(list), m_size(size)
    {}

    // return null if there is no such an argument.
    inline const format_arg* get(uint32_t index) const
    {
        return (index < m_size) ? &m_list[index] : nullptr;
    }

    inline uint32_t size() const { return m_size; }

private:
    const format_arg* m_list;
    uint32_t          m_size;
};


////////////////////////////////////////////////////////////////////////////////
// Append the formatted text to "out".
//
// They never throw. If the format is wrong, a mark is written, the rest of the
// format is copied behind it, and false is returned, so that a log is never
// lost because of a typo:
//     format("a={} b={:q}", 1, 2) -> "a=1 b={!invalid format specifier}{:q}"
//
// A width or a precision is limited to 1000000.

// {[index][:[[fill]align][sign][#][0][width][.precision][type]]}
//     align    : '<' left, '>' right, '^' center.
//     sign     : '+', '-', ' '.
//     width    : integer or "{[index]}", it counts columns: a cjk char is 2.
//     precision: integer or "{[index]}".
//     type     : integer d x X o b B c, float e E f F g G, text s, pointer p.
// A float without type and precision is the same as "out << v".
inline bool vformat(eco::string_input& out,
    const eco::string_view& format, const eco::format_args& args);

// %[index$][flags][width][.precision][length]type, it is the one of C, but:
//     1. the real type of the argument is known: "%d" also works for int64_t,
//        and std::string is an argument of "%s".
//     2. "%n" and "%a" aren't supported.
inline bool vprintf(eco::string_input& out,
    const eco::string_view& format, const eco::format_args& args);


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco);
