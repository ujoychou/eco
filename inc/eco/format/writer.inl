#pragma once
/*******************************************************************************
@ name
    writer.inl

@ function
    Write one value with a format_spec, it is shared by vformat ("{}") and
    vprintf ("%d"): the parsers check the format, the writers never fail.

@ note
    It is included at the end of <eco/string/string_input.hpp>, don't include it
    directly: the engine and string_input need each other.

@ license
    Derived from https://github.com/fmtlib/fmt, see LICENSE-THIRD-PARTY.

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/cast/cast_double_exact.hpp>
#include <cmath>


eco_namespace(eco);
eco_namespace(format_detail);
////////////////////////////////////////////////////////////////////////////////
enum align_t : uint8_t
{
    align_none,         // number: right, text: left
    align_left,
    align_right,
    align_center,
    align_zero,         // number: '0' behind the sign and the prefix
};

struct format_spec
{
    int32_t width     = 0;
    int32_t precision = -1;
    char    type      = 0;          // the lower case type char, 0: default
    bool    upper     = false;
    bool    alt       = false;      // '#'
    char    sign      = 0;          // '+', ' ' or 0: only for negative numbers
    align_t align     = align_none;
    uint8_t fill_size = 1;
    char    fill[4]   = { ' ' };    // one utf-8 char
};

// the limit of width and precision.
enum { number_max = 1000000 };


////////////////////////////////////////////////////////////////////////////////
// Parse the digits at p, p moves behind them; INT32_MAX if it is too big.
inline int32_t parse_number(const char*& p, const char* end)
{
    int64_t v = 0;
    for (; p < end && eco::number(*p); ++p)
    {
        v = v * 10 + (*p - '0');
        if (v > INT32_MAX) { v = INT32_MAX; }
    }
    return static_cast<int32_t>(v);
}

enum error_t : uint8_t
{
    error_none,
    error_format,
    error_spec,
    error_not_found,
    error_index,
    error_too_big,
    error_integer,
};

inline const char* error_text(error_t v)
{
    switch (v)
    {
    case error_none     : break;
    case error_format   : return "invalid format string";
    case error_spec     : return "invalid format specifier";
    case error_not_found: return "argument not found";
    case error_index    : return "manual and automatic index are mixed";
    case error_too_big  : return "number is too big";
    case error_integer  : return "width or precision is not integer";
    }
    return "";
}

// "{!message}" and the rest of the format: the text isn't lost.
inline bool write_error(eco::string_input& out,
    error_t error, const char* field, const char* end)
{
    const char* const message = error_text(error);
    out.append("{!", 2);
    out.append(message, static_cast<uint32_t>(strlen(message)));
    out.append("}", 1);
    out.append(field, static_cast<uint32_t>(end - field));
    return false;
}

inline bool is_integer(eco::format_arg::type_t type)
{
    return type >= eco::format_arg::type_int32
        && type <= eco::format_arg::type_uint64;
}
inline bool is_signed(eco::format_arg::type_t type)
{
    return type == eco::format_arg::type_int32
        || type == eco::format_arg::type_int64;
}
inline bool is_float(eco::format_arg::type_t type)
{
    return type == eco::format_arg::type_float
        || type == eco::format_arg::type_double;
}

// the bytes of the utf-8 char that begins with c, 1 if it is invalid.
inline uint32_t utf8_size(char c)
{
    const uint8_t v = static_cast<uint8_t>(c);
    return v < 0xC0 ? 1 : v < 0xE0 ? 2 : v < 0xF0 ? 3 : v < 0xF8 ? 4 : 1;
}


////////////////////////////////////////////////////////////////////////////////
inline void write_fill(
    eco::string_input& out, const format_spec& spec, uint32_t count)
{
    if (spec.fill_size == 1)
    {
        out.append(spec.fill[0], count);
        return;
    }
    // it is never bigger than 4, but gcc warns if it doesn't know that.
    const uint32_t size = (spec.fill_size < 4) ? spec.fill_size : 4;
    for (; count > 0 && !out.truncated(); --count)
    {
        out.append(spec.fill, size);
    }
}

// [fill]body[fill], size: the columns of the body.
template<typename body_t>
inline void write_padded(eco::string_input& out,
    const format_spec& spec, align_t align, uint32_t size, const body_t& body)
{
    const uint32_t width = static_cast<uint32_t>(spec.width);
    if (width <= size)
    {
        body();
        return;
    }
    const uint32_t count = width - size;
    const uint32_t left = (align == align_left) ? 0
        : (align == align_center) ? count / 2 : count;
    write_fill(out, spec, left);
    body();
    write_fill(out, spec, count - left);
}

// [fill][prefix][zeros]body[fill], prefix: sign and "0x".
template<typename body_t>
inline void write_number(eco::string_input& out,
    const format_spec& spec, const char* prefix, uint32_t prefix_size,
    uint32_t size, const body_t& body)
{
    const uint32_t total = prefix_size + size;
    if (spec.align == align_zero)
    {
        const uint32_t width = static_cast<uint32_t>(spec.width);
        out.append(prefix, prefix_size);
        out.append('0', width > total ? width - total : 0);
        body();
        return;
    }
    const align_t align = (spec.align == align_none) ? align_right : spec.align;
    write_padded(out, spec, align, total, [&]()
    {
        out.append(prefix, prefix_size);
        body();
    });
}


////////////////////////////////////////////////////////////////////////////////
// decimal without width and precision, sign: '-', '+', ' ' or 0.
inline void write_decimal(eco::string_input& out, uint64_t v, char sign)
{
    typedef eco::integer_to_string_decimal decimal_t;
    if (v < 100000000)
    {
        // write to the output directly: if the digits are written to the stack,
        // to copy them has to wait until these small writes are finished.
        uint32_t n = static_cast<uint32_t>(v);
        const uint32_t size = eco::decimal_digits(n) + (sign != 0);
        char* const text = out.extend(size);
        if (eco_likely(text != nullptr))
        {
            char* p = text + size;
            for (; n >= 100; n /= 100) { decimal_t::put_2(p -= 2, n % 100); }
            if (n >= 10) { decimal_t::put_2(p - 2, n); }
            else { p[-1] = static_cast<char>('0' + n); }
            if (sign != 0) { *text = sign; }
            return;
        }
    }
    char text[24];
    char* const end = text + sizeof(text);
    char* p = end - decimal_t::put(end, v);
    if (sign != 0) { *--p = sign; }
    out.append(p, static_cast<uint32_t>(end - p));
}

// type: 'd', 'x', 'o', 'b', or 0 is 'd'. precision: the min count of digits.
inline void write_int(eco::string_input& out, const format_spec& spec,
    uint64_t v, bool negative)
{
    if (spec.width == 0 && spec.precision < 0
        && (spec.type == 0 || spec.type == 'd'))
    {
        write_decimal(out, v, negative ? '-' : spec.sign);
        return;
    }

    // 64 digits (base 2), and 3 chars of the prefix in front of them.
    char text[72];
    char* const end = text + sizeof(text);
    char* p = end;

    char prefix[3];
    uint32_t prefix_size = 0;
    const char sign = negative ? '-' : spec.sign;
    if (sign != 0) { prefix[prefix_size++] = sign; }

    if (spec.type == 'x' || spec.type == 'b')
    {
        const uint32_t shift = (spec.type == 'x') ? 4 : 1;
        const uint32_t mask = (1u << shift) - 1;
        const char* const chars = spec.upper
            ? "0123456789ABCDEF" : "0123456789abcdef";
        do { *--p = chars[v & mask]; v >>= shift; } while (v > 0);
        if (spec.alt)
        {
            prefix[prefix_size++] = '0';
            prefix[prefix_size++] = static_cast<char>(
                spec.upper ? spec.type - 'a' + 'A' : spec.type);
        }
    }
    else if (spec.type == 'o')
    {
        const bool zero = (v == 0);
        do { *--p = static_cast<char>('0' + (v & 7)); v >>= 3; } while (v > 0);
        // the prefix is a digit: it isn't necessary if there is a '0'.
        if (spec.alt && !zero && spec.precision <= end - p) { *--p = '0'; }
    }
    else
    {
        p -= eco::integer_to_string_decimal::put(end, v);
    }

    const uint32_t size = static_cast<uint32_t>(end - p);
    const uint32_t zeros = (spec.precision > static_cast<int32_t>(size))
        ? static_cast<uint32_t>(spec.precision) - size : 0;
    if (zeros == 0 && spec.width == 0)
    {
        for (; prefix_size > 0; --prefix_size) { *--p = prefix[prefix_size - 1]; }
        out.append(p, static_cast<uint32_t>(end - p));
        return;
    }
    write_number(out, spec, prefix, prefix_size, zeros + size, [&]()
    {
        out.append('0', zeros);
        out.append(p, size);
    });
}


////////////////////////////////////////////////////////////////////////////////
// nan and infinity: '0' isn't a fill char of them.
inline void write_special(eco::string_input& out, format_spec spec,
    char sign, const char* text)
{
    if (spec.align == align_zero) { spec.align = align_right; }
    write_number(out, spec, &sign, sign != 0, 3, [&]()
    {
        out.append(text, 3);
    });
}

// type: 'e', 'f', 'g', or 0 is 'g'. The precision is 6 if it isn't set.
inline void write_float(eco::string_input& out, const format_spec& spec, double v)
{
    const bool negative = std::signbit(v);
    const char sign = negative ? '-' : spec.sign;
    if (!std::isfinite(v))
    {
        write_special(out, spec, sign, std::isnan(v)
            ? (spec.upper ? "NAN" : "nan") : (spec.upper ? "INF" : "inf"));
        return;
    }

    // digits: d.ddd * 10^e, frac: count of the digits behind the point.
    typedef eco::cast_detail::double_to_exact exact_t;
    char buff[exact_t::capacity];
    eco::cast_detail::exact_digits d;
    int32_t frac = (spec.precision < 0) ? 6 : spec.precision;
    bool scientific = (spec.type == 'e');
    if (spec.type == 'f')
    {
        d = exact_t::fixed(v, frac, buff);
    }
    else if (spec.type == 'e')
    {
        d = exact_t::significant(v, frac + 1, buff);
    }
    else
    {
        const int32_t count = (frac == 0) ? 1 : frac;
        d = exact_t::significant(v, count, buff);
        scientific = (d.e < -4 || d.e >= count);
        if (!spec.alt)
        {
            while (d.size > 1 && d.text[d.size - 1] == '0') { --d.size; }
        }
        const int32_t size = spec.alt ? count : d.size;
        frac = size - 1 - (scientific ? 0 : d.e);
        if (frac < 0) { frac = 0; }
    }

    const uint32_t point = (frac > 0 || spec.alt);
    if (scientific)
    {
        // d[.ddd]e+dd
        char exp[8];
        uint32_t n = 0;
        uint32_t e = static_cast<uint32_t>(d.e < 0 ? -d.e : d.e);
        exp[n++] = spec.upper ? 'E' : 'e';
        exp[n++] = (d.e < 0) ? '-' : '+';
        if (e >= 100) { exp[n++] = static_cast<char>('0' + e / 100); e %= 100; }
        eco::integer_to_string_decimal::put_2(&exp[n], e);
        n += 2;
        write_number(out, spec, &sign, sign != 0, 1 + point + frac + n, [&]()
        {
            out.append(d.text, 1);
            out.append('.', point);
            out.append(d.text + 1, static_cast<uint32_t>(d.size - 1));
            out.append('0', static_cast<uint32_t>(frac - (d.size - 1)));
            out.append(exp, n);
        });
        return;
    }

    const int32_t int_size = (d.e < 0) ? 1 : d.e + 1;
    write_number(out, spec, &sign, sign != 0, int_size + point + frac, [&]()
    {
        // the digits in front of the point, and the zeros behind it.
        const int32_t n = (d.e < 0) ? 0 : (d.size < int_size ? d.size : int_size);
        const int32_t rest = d.size - n;
        const int32_t zeros = (rest > 0 && d.e < 0) ? -d.e - 1 : 0;
        out.append(d.text, static_cast<uint32_t>(n));
        out.append('0', static_cast<uint32_t>(int_size - n));
        out.append('.', point);
        out.append('0', static_cast<uint32_t>(zeros));
        out.append(d.text + n, static_cast<uint32_t>(rest));
        out.append('0', static_cast<uint32_t>(frac - zeros - rest));
    });
}


////////////////////////////////////////////////////////////////////////////////
// the shortest text, it is the same as "out << v".
template<typename float_t>
inline void write_shortest(
    eco::string_input& out, format_spec spec, float_t v)
{
    const eco::c_str str(v);
    const char* text = str.value();
    uint32_t size = str.size();
    if (spec.width == 0 && spec.sign == 0 && !spec.alt)
    {
        out.append(text, size);
        return;
    }

    char sign = (v != v) ? 0 : spec.sign;       // nan has no sign
    if (*text == '-') { sign = '-'; ++text; --size; }
    const bool finite = std::isfinite(v);
    if (!finite && spec.align == align_zero) { spec.align = align_right; }
    // '#': there is always a point in a fixedpoint number.
    const uint32_t point = (spec.alt && finite && memchr(text, '.', size) == 0
        && memchr(text, 'E', size) == 0) ? 2 : 0;
    write_number(out, spec, &sign, sign != 0, size + point, [&]()
    {
        out.append(text, size);
        out.append(".0", point);
    });
}


////////////////////////////////////////////////////////////////////////////////
// width and precision are counted in bytes (C).
inline void write_bytes(eco::string_input& out, const format_spec& spec,
    const char* text, uint32_t size)
{
    if (spec.precision >= 0 && static_cast<uint32_t>(spec.precision) < size)
    {
        size = static_cast<uint32_t>(spec.precision);
    }
    const align_t align = (spec.align == align_none) ? align_left : spec.align;
    write_padded(out, spec, align, size, [&]() { out.append(text, size); });
}

// decode one utf-8 char at p, size: the bytes of it. An invalid byte is one
// char.
inline uint32_t utf8_decode(const char* p, const char* end, uint32_t& size)
{
    const uint8_t c = static_cast<uint8_t>(*p);
    size = utf8_size(*p);
    if (size == 1) { return c; }
    uint32_t v = c & (0x7Fu >> size);
    for (uint32_t i = 1; i < size; ++i)
    {
        if (p + i >= end || (p[i] & 0xC0) != 0x80)
        {
            size = 1;
            return c;
        }
        v = (v << 6) | (p[i] & 0x3F);
    }
    return v;
}

// the columns of a char in a terminal: 2 for East Asian Wide and emoji.
inline uint32_t columns_of(uint32_t c)
{
    static const uint32_t wide_chars[][2] = {
        {0x1100, 0x115F}, {0x231A, 0x231B}, {0x2329, 0x232A}, {0x23E9, 0x23EC},
        {0x23F0, 0x23F0}, {0x23F3, 0x23F3}, {0x25FD, 0x25FE}, {0x2614, 0x2615},
        {0x2630, 0x2637}, {0x2648, 0x2653}, {0x267F, 0x267F}, {0x268A, 0x268F},
        {0x2693, 0x2693}, {0x26A1, 0x26A1}, {0x26AA, 0x26AB}, {0x26BD, 0x26BE},
        {0x26C4, 0x26C5}, {0x26CE, 0x26CE}, {0x26D4, 0x26D4}, {0x26EA, 0x26EA},
        {0x26F2, 0x26F3}, {0x26F5, 0x26F5}, {0x26FA, 0x26FA}, {0x26FD, 0x26FD},
        {0x2705, 0x2705}, {0x270A, 0x270B}, {0x2728, 0x2728}, {0x274C, 0x274C},
        {0x274E, 0x274E}, {0x2753, 0x2755}, {0x2757, 0x2757}, {0x2795, 0x2797},
        {0x27B0, 0x27B0}, {0x27BF, 0x27BF}, {0x2B1B, 0x2B1C}, {0x2B50, 0x2B50},
        {0x2B55, 0x2B55}, {0x2E80, 0x2E99}, {0x2E9B, 0x2EF3}, {0x2F00, 0x2FD5},
        {0x2FF0, 0x303E}, {0x3041, 0x3096}, {0x3099, 0x30FF}, {0x3105, 0x312F},
        {0x3131, 0x318E}, {0x3190, 0x31E5}, {0x31EF, 0x321E}, {0x3220, 0x3247},
        {0x3250, 0xA48C}, {0xA490, 0xA4C6}, {0xA960, 0xA97C}, {0xAC00, 0xD7A3},
        {0xF900, 0xFAFF}, {0xFE10, 0xFE19}, {0xFE30, 0xFE52}, {0xFE54, 0xFE66},
        {0xFE68, 0xFE6B}, {0xFF01, 0xFF60}, {0xFFE0, 0xFFE6},
        {0x16FE0, 0x16FE4}, {0x16FF0, 0x16FF1}, {0x17000, 0x187F7},
        {0x18800, 0x18CD5}, {0x18CFF, 0x18D08}, {0x1AFF0, 0x1AFF3},
        {0x1AFF5, 0x1AFFB}, {0x1AFFD, 0x1AFFE}, {0x1B000, 0x1B122},
        {0x1B132, 0x1B132}, {0x1B150, 0x1B152}, {0x1B155, 0x1B155},
        {0x1B164, 0x1B167}, {0x1B170, 0x1B2FB}, {0x1D300, 0x1D356},
        {0x1D360, 0x1D376}, {0x1F004, 0x1F004}, {0x1F0CF, 0x1F0CF},
        {0x1F18E, 0x1F18E}, {0x1F191, 0x1F19A}, {0x1F200, 0x1F202},
        {0x1F210, 0x1F23B}, {0x1F240, 0x1F248}, {0x1F250, 0x1F251},
        {0x1F260, 0x1F265}, {0x1F300, 0x1F64F}, {0x1F680, 0x1F6C5},
        {0x1F6CC, 0x1F6CC}, {0x1F6D0, 0x1F6D2}, {0x1F6D5, 0x1F6D7},
        {0x1F6DC, 0x1F6DF}, {0x1F6EB, 0x1F6EC}, {0x1F6F4, 0x1F6FC},
        {0x1F7E0, 0x1F7EB}, {0x1F7F0, 0x1F7F0}, {0x1F900, 0x1F9FF},
        {0x1FA70, 0x1FA7C}, {0x1FA80, 0x1FA89}, {0x1FA8F, 0x1FAC6},
        {0x1FACE, 0x1FADC}, {0x1FADF, 0x1FAE9}, {0x1FAF0, 0x1FAF8},
        {0x20000, 0x2FFFD}, {0x30000, 0x3FFFD},
    };
    if (c < wide_chars[0][0]) { return 1; }
    // find the last range that begins at c or in front of it.
    size_t begin = 0;
    size_t end = sizeof(wide_chars) / sizeof(wide_chars[0]);
    while (end - begin > 1)
    {
        const size_t mid = (begin + end) / 2;
        (wide_chars[mid][0] <= c ? begin : end) = mid;
    }
    return 1 + (c <= wide_chars[begin][1]);
}

// width and precision are counted in columns, a cjk char has 2 columns.
inline void write_text(eco::string_input& out, const format_spec& spec,
    const char* text, uint32_t size)
{
    if (spec.width == 0 && spec.precision < 0)
    {
        out.append(text, size);
        return;
    }
    const uint32_t max = static_cast<uint32_t>(spec.precision);     // -1: none
    const char* const end = text + size;
    const char* p = text;
    uint32_t columns = 0;
    while (p < end)
    {
        uint32_t n = 1;
        const uint32_t c = columns_of(utf8_decode(p, end, n));
        if (columns + c > max) { break; }
        columns += c;
        p += n;
    }
    const align_t align = (spec.align == align_none) ? align_left : spec.align;
    write_padded(out, spec, align, columns, [&]()
    {
        out.append(text, static_cast<uint32_t>(p - text));
    });
}


////////////////////////////////////////////////////////////////////////////////
inline void write_pointer(eco::string_input& out, format_spec spec, const void* v)
{
    spec.type = 'x';
    spec.alt = true;
    spec.sign = 0;
    spec.precision = -1;
    write_int(out, spec, reinterpret_cast<uintptr_t>(v), false);
}

// the text of operator<<: its size must be known before it is padded.
inline std::string custom_text(const eco::format_arg& arg)
{
    std::string text;
    eco::format_output<std::string> output(text);
    arg.custom(output, arg.p);
    output.flush();
    return text;
}


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(format_detail);
eco_namespace_end(eco);
