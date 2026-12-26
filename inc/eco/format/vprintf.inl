#pragma once
/*******************************************************************************
@ name
    vprintf.inl

@ function
    eco::vprintf: the "%d" style, the syntax is in <eco/format/arg.hpp>.

@ note
    It is included at the end of <eco/string/string_input.hpp>, don't include it
    directly: the engine and string_input need each other.

@ license
    Derived from https://github.com/fmtlib/fmt (printf.h), see
    LICENSE-THIRD-PARTY.

--------------------------------------------------------------------------------
@ [2026-12-26] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/format/writer.inl>


eco_namespace(eco);
eco_namespace(format_detail);
////////////////////////////////////////////////////////////////////////////////
class printf_parser
{
public:
    inline printf_parser(eco::string_input& out,
        const eco::string_view& format, const eco::format_args& args)
        : m_out(out), m_args(args)
        , m_pos(format.c_str()), m_end(m_pos + format.size())
    {}

    inline bool parse()
    {
        while (m_pos < m_end)
        {
            const char* const field = static_cast<const char*>(
                memchr(m_pos, '%', static_cast<size_t>(m_end - m_pos)));
            if (field == nullptr) { break; }
            append(m_pos, field);
            m_pos = field + 1;
            if (peek() == '%')
            {
                m_out.append('%', 1);
                ++m_pos;
                continue;
            }
            if (!parse_field())
            {
                return write_error(m_out, m_error, field, m_end);
            }
        }
        append(m_pos, m_end);
        return true;
    }

private:
    inline void append(const char* begin, const char* end)
    {
        m_out.append(begin, static_cast<uint32_t>(end - begin));
    }
    inline bool fail(error_t error)
    {
        m_error = error;
        return false;
    }
    // the next char, '\0' if it is the end.
    inline char peek() const
    {
        return (m_pos < m_end) ? *m_pos : '\0';
    }

    // index: [1, n] of "%1$d", or -1 for the next one. null if it is wrong.
    inline const eco::format_arg* get_arg(int32_t index)
    {
        if (index < 0 ? m_next < 0 : m_next > 0)
        {
            m_error = error_index;
            return nullptr;
        }
        if (index < 0) { index = m_next++; }
        else { --index; m_next = -1; }      // 0 -> -1: not found
        const eco::format_arg* arg = m_args.get(static_cast<uint32_t>(index));
        if (arg == nullptr) { m_error = error_not_found; }
        return arg;
    }

    // the argument of '*' or "*1$": width or precision.
    bool parse_star(int64_t& v)
    {
        int32_t index = -1;
        if (eco::number(peek()))
        {
            index = parse_number(m_pos, m_end);
            if (peek() != '$') { return fail(error_spec); }
            ++m_pos;
        }
        const eco::format_arg* const arg = get_arg(index);
        if (arg == nullptr) { return false; }
        if (!is_integer(arg->type))
        {
            return fail(error_integer);
        }
        // a huge uint64_t is negative, but it is out of range, too.
        v = arg->i;
        return (v >= -number_max && v <= number_max)
            || fail(error_too_big);
    }

    inline void parse_flags(format_spec& spec, bool& zero)
    {
        for (; ; ++m_pos)
        {
            switch (peek())
            {
            case '-': spec.align = align_left; break;
            case '+': spec.sign = '+'; break;
            case ' ': if (spec.sign == 0) { spec.sign = ' '; } break;
            case '#': spec.alt = true; break;
            case '0': zero = true; break;
            default : return;
            }
        }
    }

    // [index$][flags][width][.precision][length]type
    bool parse_field()
    {
        format_spec spec;
        spec.align = align_right;
        bool zero = false;

        // "%1$": the digits are an index, or else they are '0' flag and width.
        int32_t index = -1;
        const char* const begin = m_pos;
        if (eco::number(peek()))
        {
            index = parse_number(m_pos, m_end);
            if (peek() == '$') { ++m_pos; }
            else { index = -1; m_pos = begin; }
        }
        parse_flags(spec, zero);

        if (eco::number(peek()))
        {
            spec.width = parse_number(m_pos, m_end);
            if (spec.width > number_max) { return fail(error_too_big); }
        }
        else if (peek() == '*')
        {
            ++m_pos;
            int64_t v = 0;
            if (!parse_star(v)) { return false; }
            if (v < 0) { spec.align = align_left; v = -v; }
            spec.width = static_cast<int32_t>(v);
        }

        if (peek() == '.')
        {
            ++m_pos;
            if (peek() == '*')
            {
                ++m_pos;
                int64_t v = 0;
                if (!parse_star(v)) { return false; }
                // a negative precision is the same as no precision.
                spec.precision = (v < 0) ? -1 : static_cast<int32_t>(v);
            }
            else
            {
                spec.precision = parse_number(m_pos, m_end);
                if (spec.precision > number_max)
                {
                    return fail(error_too_big);
                }
            }
        }

        const eco::format_arg* const arg = get_arg(index);
        if (arg == nullptr) { return false; }
        const uint32_t bits = parse_length();
        if (m_pos >= m_end) { return fail(error_format); }
        if (zero && spec.align != align_left) { spec.align = align_zero; }
        return write(spec, *m_pos++, bits, *arg)
            || fail(error_spec);
    }

    // h, hh, l, ll, j, z, t, L: return the bits of the integer, 0 if there is
    // no length.
    inline uint32_t parse_length()
    {
        const char c = peek();
        switch (c)
        {
        case 'h': case 'l':
            ++m_pos;
            if (peek() == c)
            {
                ++m_pos;
                return (c == 'h') ? 8 : 64;
            }
            return (c == 'h') ? 16 : sizeof(long) * 8;
        case 'j': ++m_pos; return sizeof(intmax_t) * 8;
        case 'z': ++m_pos; return sizeof(size_t) * 8;
        case 't': ++m_pos; return sizeof(ptrdiff_t) * 8;
        case 'L': ++m_pos; return 0;
        }
        return 0;
    }

private:
    // return false if the type doesn't match the argument.
    bool write(format_spec& spec, char type,
        uint32_t bits, const eco::format_arg& arg)
    {
        spec.type = eco::to_lower(type);
        spec.upper = eco::upper(type);
        if (arg.type >= eco::format_arg::type_bool
            && arg.type <= eco::format_arg::type_uint64)
        {
            return write_integer(spec, type, bits, arg);
        }
        if (is_float(arg.type))
        {
            if (spec.type != 'e' && spec.type != 'f' && spec.type != 'g')
            {
                return false;
            }
            write_float(m_out, spec, arg.type == eco::format_arg::type_float
                ? static_cast<double>(arg.f) : arg.d);
            return true;
        }

        // '0' is only for numbers.
        if (spec.align == align_zero) { spec.align = align_right; }
        switch (arg.type)
        {
        case eco::format_arg::type_cstr:
            if (type == 'p') { break; }
            if (type != 's') { return false; }
            write_cstr(spec, arg.s);
            return true;
        case eco::format_arg::type_str:
            if (type != 's') { return false; }
            write_bytes(m_out, spec, arg.s, arg.size);
            return true;
        case eco::format_arg::type_custom:
            if (type != 's') { return false; }
            return write_custom(spec, arg);
        case eco::format_arg::type_pointer:
            if (type != 'p') { return false; }
            break;
        default:
            return false;
        }
        write_pointer(m_out, spec, arg.p);
        return true;
    }

    bool write_integer(format_spec& spec, char type,
        uint32_t bits, const eco::format_arg& arg)
    {
        if (type == 'c')
        {
            const char c = static_cast<char>(arg.u);
            if (spec.align == align_zero) { spec.align = align_right; }
            spec.precision = -1;
            write_bytes(m_out, spec, &c, 1);
            return true;
        }

        // convert the argument to the type of the format: it is cut to `bits`,
        // but a small negative number isn't extended to a large unsigned one.
        const bool is_signed = (type == 'd' || type == 'i');
        const uint32_t own =
            (arg.type == eco::format_arg::type_char) ? 8
            : (arg.type == eco::format_arg::type_int64
                || arg.type == eco::format_arg::type_uint64) ? 64 : 32;
        if (bits == 0 || (!is_signed && bits > own)) { bits = own; }
        uint64_t v = arg.u;
        if (bits < 64) { v &= (uint64_t{1} << bits) - 1; }
        bool negative = false;
        if (is_signed && ((v >> (bits - 1)) & 1) != 0)
        {
            negative = true;
            v = (uint64_t{0} - v) & (~uint64_t{0} >> (64 - bits));
        }

        switch (type)
        {
        case 'd': case 'i': spec.type = 'd'; break;
        case 'u': spec.type = 'd'; spec.sign = 0; break;
        case 'o': case 'x': case 'X': spec.sign = 0; break;
        default : return false;
        }
        // '0' is ignored if there is a precision.
        if (spec.precision >= 0 && spec.align == align_zero)
        {
            spec.align = align_right;
        }
        if (v == 0)
        {
            // no "0x" for 0; "%.0d" of 0 is empty, but "%#.0o" is "0".
            if (spec.precision == 0 && !(spec.alt && type == 'o'))
            {
                write_bytes(m_out, no_precision(spec), &spec.sign, spec.sign != 0);
                return true;
            }
            spec.alt = false;
        }
        write_int(m_out, spec, v, negative);
        return true;
    }

    static inline format_spec no_precision(format_spec spec)
    {
        spec.precision = -1;
        return spec;
    }

    inline void write_cstr(const format_spec& spec, const char* text)
    {
        if (text == nullptr) { text = "(null)"; }
        size_t size = 0;
        if (spec.precision >= 0)
        {
            // the text may have no '\0': don't read behind the precision.
            while (size < static_cast<size_t>(spec.precision) && text[size] != 0)
            {
                ++size;
            }
        }
        else
        {
            size = strlen(text);
        }
        write_bytes(m_out, spec, text, static_cast<uint32_t>(size));
    }

    inline bool write_custom(const format_spec& spec, const eco::format_arg& arg)
    {
        if (spec.width == 0 && spec.precision < 0)
        {
            arg.custom(m_out, arg.p);
            return true;
        }
        const std::string text = custom_text(arg);
        write_bytes(m_out, spec, text.data(), static_cast<uint32_t>(text.size()));
        return true;
    }

private:
    eco::string_input&      m_out;
    const eco::format_args& m_args;
    const char*             m_pos;
    const char* const       m_end;
    error_t                 m_error = error_none;
    int32_t                 m_next = 0;     // the next index, -1: manual
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(format_detail);


////////////////////////////////////////////////////////////////////////////////
inline bool vprintf(eco::string_input& out,
    const eco::string_view& format, const eco::format_args& args)
{
    return format_detail::printf_parser(out, format, args).parse();
}


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco);
