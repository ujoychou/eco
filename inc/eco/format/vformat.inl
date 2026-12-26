#pragma once
/*******************************************************************************
@ name
    vformat.inl

@ function
    eco::vformat: the "{}" style, the syntax is in <eco/format/arg.hpp>.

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
#include <eco/format/writer.inl>


eco_namespace(eco);
eco_namespace(format_detail);
////////////////////////////////////////////////////////////////////////////////
inline align_t to_align(char c)
{
    return c == '<' ? align_left : c == '>' ? align_right
        : c == '^' ? align_center : align_none;
}


////////////////////////////////////////////////////////////////////////////////
class format_parser
{
public:
    inline format_parser(eco::string_input& out,
        const eco::string_view& format, const eco::format_args& args)
        : m_out(out), m_args(args)
        , m_pos(format.c_str()), m_end(m_pos + format.size())
    {}

    inline bool parse()
    {
        const char* text = m_pos;
        while (m_pos < m_end)
        {
            const char c = *m_pos;
            if (c != '{' && c != '}')
            {
                ++m_pos;
                continue;
            }
            append(text, m_pos);
            const char* const field = m_pos++;
            if (m_pos < m_end && *m_pos == c)       // "{{" "}}"
            {
                text = m_pos++;
                continue;
            }
            if (c == '{' && peek() == '}' && write_plain())     // "{}"
            {
                text = ++m_pos;
                continue;
            }
            if (c == '}') { m_error = error_format; }
            if (c == '}' || !parse_field())
            {
                return write_error(m_out, m_error, field, m_end);
            }
            text = m_pos;
        }
        append(text, m_pos);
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

    // "{}" is the most common field: write it without a format_spec. return false
    // if the other types or an error must be handled by parse_field().
    inline bool write_plain()
    {
        if (m_next < 0) { return false; }
        const eco::format_arg* const arg =
            m_args.get(static_cast<uint32_t>(m_next));
        if (arg == nullptr) { return false; }
        switch (arg->type)
        {
        case eco::format_arg::type_int32:
        case eco::format_arg::type_int64:
            write_decimal(m_out, arg->i < 0 ? uint64_t{0} - arg->u : arg->u,
                arg->i < 0 ? '-' : 0);
            break;
        case eco::format_arg::type_uint32:
        case eco::format_arg::type_uint64:
            write_decimal(m_out, arg->u, 0);
            break;
        case eco::format_arg::type_str:
            m_out.append(arg->s, arg->size);
            break;
        default:
            return false;
        }
        ++m_next;
        return true;
    }

    // [index]: null if it is wrong.
    inline const eco::format_arg* parse_index()
    {
        int32_t index = 0;
        if (eco::number(peek()))
        {
            if (m_next > 0) { return fail(error_index), nullptr; }
            m_next = -1;
            index = parse_number(m_pos, m_end);
        }
        else
        {
            if (m_next < 0) { return fail(error_index), nullptr; }
            index = m_next++;
        }
        const eco::format_arg* arg = m_args.get(static_cast<uint32_t>(index));
        if (arg == nullptr) { m_error = error_not_found; }
        return arg;
    }

    // [index][:spec]}
    inline bool parse_field()
    {
        // index: digits, or nothing.
        const char c = peek();
        if (c != '}' && c != ':' && !eco::number(c))
        {
            return fail(error_format);
        }
        const eco::format_arg* const arg = parse_index();
        if (arg == nullptr) { return false; }

        format_spec spec;
        if (peek() == ':')
        {
            ++m_pos;
            if (!parse_spec(spec, arg->type)) { return false; }
        }
        if (peek() != '}') { return fail(error_format); }
        if (!write(spec, *arg)) { return fail(error_spec); }
        ++m_pos;
        return true;
    }

    // integer or "{[index]}"
    bool parse_dynamic(int32_t& v)
    {
        if (peek() != '{')
        {
            v = parse_number(m_pos, m_end);
            return v <= number_max || fail(error_too_big);
        }
        ++m_pos;
        if (peek() != '}' && !eco::number(peek())) { return fail(error_format); }
        const eco::format_arg* const arg = parse_index();
        if (arg == nullptr) { return false; }
        if (peek() != '}') { return fail(error_format); }
        ++m_pos;
        if (!is_integer(arg->type)) { return fail(error_integer); }
        // a negative number is too big, too.
        if (arg->u > number_max) { return fail(error_too_big); }
        v = static_cast<int32_t>(arg->u);
        return true;
    }

    // [[fill]align][sign][#][0][width][.precision][type]
    bool parse_spec(format_spec& spec, eco::format_arg::type_t type)
    {
        const bool numeric = type >= eco::format_arg::type_bool
            && type <= eco::format_arg::type_double;

        const uint32_t size = utf8_size(peek());
        if (static_cast<uint32_t>(m_end - m_pos) > size
            && to_align(m_pos[size]) != align_none)
        {
            if (*m_pos == '{' || *m_pos == '}') { return fail(error_spec); }
            memcpy(spec.fill, m_pos, size);
            spec.fill_size = static_cast<uint8_t>(size);
            spec.align = to_align(m_pos[size]);
            m_pos += size + 1;
        }
        else if (to_align(peek()) != align_none)
        {
            spec.align = to_align(*m_pos++);
        }

        if (peek() == '+' || peek() == '-' || peek() == ' ')
        {
            if (!is_signed(type) && !is_float(type)) { return fail(error_spec); }
            if (*m_pos != '-') { spec.sign = *m_pos; }
            ++m_pos;
        }
        if (peek() == '#')
        {
            if (!numeric) { return fail(error_spec); }
            spec.alt = true;
            ++m_pos;
        }
        if (peek() == '0')
        {
            if (!numeric) { return fail(error_spec); }
            // '0' is ignored if there is an align.
            if (spec.align == align_none) { spec.align = align_zero; }
            ++m_pos;
        }
        if (eco::number(peek()) || peek() == '{')
        {
            if (!parse_dynamic(spec.width)) { return false; }
        }
        if (peek() == '.')
        {
            ++m_pos;
            if (numeric && !is_float(type)) { return fail(error_spec); }
            if (type == eco::format_arg::type_pointer) { return fail(error_spec); }
            if (!eco::number(peek()) && peek() != '{') { return fail(error_spec); }
            if (!parse_dynamic(spec.precision)) { return false; }
        }
        if (eco::letter(peek()))
        {
            const char c = *m_pos++;
            spec.type = eco::to_lower(c);
            spec.upper = eco::upper(c);
            if (spec.upper && strchr("XBEFG", c) == nullptr)
            {
                return fail(error_spec);
            }
        }
        return peek() == '}' || fail(error_spec);
    }

private:
    // return false if the spec doesn't match the type of the argument.
    bool write(format_spec& spec, const eco::format_arg& arg)
    {
        switch (arg.type)
        {
        case eco::format_arg::type_bool:
            if (spec.type == 0 || spec.type == 's')
            {
                if (spec.alt || spec.align == align_zero) { return false; }
                write_text(m_out, spec, arg.u ? "true" : "false", arg.u ? 4 : 5);
                return true;
            }
            return spec.type != 'c' && write_integer(spec, arg.u, false);

        case eco::format_arg::type_char:
            if (spec.type == 0) { spec.type = 'c'; }
            // char is unsigned as a number, on all the platforms.
            return write_integer(
                spec, static_cast<unsigned char>(arg.i), false);

        case eco::format_arg::type_int32:
        case eco::format_arg::type_int64:
            return write_integer(spec,
                arg.i < 0 ? uint64_t{0} - arg.u : arg.u, arg.i < 0);

        case eco::format_arg::type_uint32:
        case eco::format_arg::type_uint64:
            return write_integer(spec, arg.u, false);

        case eco::format_arg::type_float:
            if (spec.type == 0 && spec.precision < 0)
            {
                write_shortest(m_out, spec, arg.f);
                return true;
            }
            return write_real(spec, arg.f);

        case eco::format_arg::type_double:
            if (spec.type == 0 && spec.precision < 0)
            {
                write_shortest(m_out, spec, arg.d);
                return true;
            }
            return write_real(spec, arg.d);

        case eco::format_arg::type_cstr:
            if (spec.type == 'p' && spec.precision < 0)
            {
                write_pointer(m_out, spec, arg.s);
                return true;
            }
            return write_string(spec, arg.s ? arg.s : "(null)",
                static_cast<uint32_t>(arg.s ? strlen(arg.s) : 6));

        case eco::format_arg::type_str:
            return write_string(spec, arg.s, arg.size);

        case eco::format_arg::type_pointer:
            if (spec.type != 0 && spec.type != 'p') { return false; }
            write_pointer(m_out, spec, arg.p);
            return true;

        case eco::format_arg::type_custom:
            return write_custom(spec, arg);

        case eco::format_arg::type_none:
            break;
        }
        return false;
    }

    inline bool write_integer(const format_spec& spec, uint64_t v, bool negative)
    {
        switch (spec.type)
        {
        case 0: case 'd': case 'x': case 'o': case 'b':
            write_int(m_out, spec, v, negative);
            return true;
        case 'c':
            break;
        default:
            return false;
        }
        if (spec.sign != 0 || spec.alt || spec.align == align_zero
            || negative || v > 0xFF)
        {
            return false;
        }
        const char c = static_cast<char>(v);
        write_bytes(m_out, spec, &c, 1);
        return true;
    }

    inline bool write_real(const format_spec& spec, double v)
    {
        if (spec.type != 0 && spec.type != 'e'
            && spec.type != 'f' && spec.type != 'g')
        {
            return false;
        }
        write_float(m_out, spec, v);
        return true;
    }

    inline bool write_string(
        const format_spec& spec, const char* text, uint32_t size)
    {
        if (spec.type != 0 && spec.type != 's') { return false; }
        write_text(m_out, spec, text, size);
        return true;
    }

    inline bool write_custom(const format_spec& spec, const eco::format_arg& arg)
    {
        if (spec.type != 0 && spec.type != 's') { return false; }
        if (spec.width == 0 && spec.precision < 0)
        {
            arg.custom(m_out, arg.p);
            return true;
        }
        const std::string text = custom_text(arg);
        return write_string(
            spec, text.data(), static_cast<uint32_t>(text.size()));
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
inline bool vformat(eco::string_input& out,
    const eco::string_view& format, const eco::format_args& args)
{
    return format_detail::format_parser(out, format, args).parse();
}


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco);
