#pragma once
/*******************************************************************************
@ name
xml: a strict and fast xml 1.0 parser, that is used to read config files.

@ function
    eco::xml::document doc;
    eco::parse_result r = doc.load_file("eco.xml");
    if (!r) { cout << r.text(); }           // "line 3, column 5: ..."

    eco::xml::node log = doc.root().child("logging");
    bool async = log.child("async").attr("value").as<bool>(true);
    for (eco::xml::node sink : log) { sink.name(); sink.text(); }

@ exception
std::bad_alloc, if there is no memory.

@ note
1. It is a non-validating parser, a text that isn't well-formed is an error.
2. A missing node or attribute is null, reading it is safe: name and text are
   empty, as() returns the default value.
3. All the texts end with '\0', and they are valid as long as the document.
4. Comments and processing instructions are checked and skipped. Adjacent text
   and CDATA are one text. Blank text between elements is skipped, except for
   parse_flag::keep_blank.
5. Namespaces are not resolved: the name of "<a:b>" is "a:b".
6. Not supported, it is an error: encodings except utf-8, and the internal
   subset of DOCTYPE (there are no custom entities, so XXE and entity expansion
   attacks are impossible).
7. The parser and the tree are not recursive, the depth is not limited.

--------------------------------------------------------------------------------
@ [2026-12-25] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/markup/markup_def.hpp>
#include <vector>


eco_namespace(eco);
eco_namespace(xml);
////////////////////////////////////////////////////////////////////////////////
enum class parse_flag : uint32_t
{
    none        = 0,
    keep_blank  = 1,        // keep the text that only has whitespace.
};


eco_namespace(detail);
////////////////////////////////////////////////////////////////////////////////
struct attr_data
{
    const char* name = nullptr;
    const char* value = nullptr;
    uint32_t    name_size = 0;
    uint32_t    value_size = 0;
    attr_data*  next = nullptr;
};

struct node_data
{
    const char* name = nullptr;         // null: it is a text node.
    const char* value = nullptr;        // the first text of an element.
    uint32_t    name_size = 0;
    uint32_t    value_size = 0;
    node_data*  parent = nullptr;
    node_data*  first = nullptr;
    node_data*  last = nullptr;
    node_data*  next = nullptr;
    attr_data*  attrs = nullptr;
};


////////////////////////////////////////////////////////////////////////////////
struct char_table
{
    enum : uint8_t { space = 1, name = 2, name_start = 4 };
    uint8_t flag[256];

    constexpr char_table() : flag()
    {
        for (int c = 'a'; c <= 'z'; ++c) { flag[c] = name | name_start; }
        for (int c = 'A'; c <= 'Z'; ++c) { flag[c] = name | name_start; }
        for (int c = '0'; c <= '9'; ++c) { flag[c] = name; }
        flag[int(':')] = name | name_start;
        flag[int('_')] = name | name_start;
        flag[int('-')] = name;
        flag[int('.')] = name;
        flag[int(' ')] = space;
        flag[int('\t')] = space;
        flag[int('\n')] = space;
    }

    inline bool is(char c, uint8_t f) const
    {
        return (flag[static_cast<uint8_t>(c)] & f) != 0;
    }
};
inline constexpr char_table chars;

// NameStartChar and NameChar of xml 1.0 (5th edition), except ascii.
inline bool is_name_start(uint32_t c)
{
    return (c >= 0xC0 && c <= 0x2FF && c != 0xD7 && c != 0xF7)
        || (c >= 0x370 && c <= 0x1FFF && c != 0x37E)
        || c == 0x200C || c == 0x200D
        || (c >= 0x2070 && c <= 0x218F) || (c >= 0x2C00 && c <= 0x2FEF)
        || (c >= 0x3001 && c <= 0xD7FF) || (c >= 0xF900 && c <= 0xFDCF)
        || (c >= 0xFDF0 && c <= 0xFFFD) || (c >= 0x10000 && c <= 0xEFFFF);
}
inline bool is_name_char(uint32_t c)
{
    return is_name_start(c) || c == 0xB7 || (c >= 0x300 && c <= 0x36F)
        || c == 0x203F || c == 0x2040;
}


////////////////////////////////////////////////////////////////////////////////
// Parse the text in place: references are decoded where they are, names and
// values are ended by '\0'. The char behind a name or a value is overwritten
// only after it has been parsed.
class parser
{
public:
    const char* error = nullptr;
    const char* error_pos = nullptr;

    inline parser(eco::markup_detail::arena& mem,
        const eco::markup_detail::source& src, bool keep_blank)
        : m_mem(mem), m_begin(src.begin), m_end(src.end)
        , m_keep_blank(keep_blank)
    {}

    // return the root element, null if there is an error.
    inline node_data* parse()
    {
        char* p = m_begin;
        if (!prolog(p)) { return nullptr; }
        node_data* root = element(p);
        return (root != nullptr && epilog(p)) ? root : nullptr;
    }

private:
    inline bool fail(const char* message, const char* pos)
    {
        error = message;
        error_pos = pos;
        return false;
    }

    // the error at the end of text is always "unexpected end".
    inline bool fail_at(const char* message, const char* pos)
    {
        return fail(pos == m_end ? "unexpected end of the text" : message, pos);
    }

    static eco_inline_force void skip_space(char*& p)
    {
        while (chars.is(*p, char_table::space)) { ++p; }
    }

    // return the end of the name, or p if there isn't a name.
    eco_inline_force char* scan_name(char* p) const
    {
        char* const begin = p;
        if (chars.is(*p, char_table::name_start))
        {
            do { ++p; } while (chars.is(*p, char_table::name));
        }
        return (static_cast<uint8_t>(*p) < 0x80) ? p : scan_name_utf8(begin, p);
    }

    eco_inline_never char* scan_name_utf8(char* const begin, char* p) const
    {
        for (;;)
        {
            if (static_cast<uint8_t>(*p) < 0x80)
            {
                if (p == begin || !chars.is(*p, char_table::name)) { return p; }
                ++p;
                continue;
            }
            uint32_t code = 0;
            const uint32_t n = eco::markup_detail::utf8_decode(p, m_end, code);
            if (!(p == begin ? is_name_start(code) : is_name_char(code)))
            {
                return p;
            }
            p += n;
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // p is at '&': write the character to out, that is never longer than the
    // reference.
    inline bool reference(char*& p, char*& out)
    {
        using namespace eco::markup_detail;
        char* const begin = p;
        ++p;
        if (*p != '#')
        {
            char c = 0;
            if (starts_with(p, "lt;"))        { c = '<';  p += 3; }
            else if (starts_with(p, "gt;"))   { c = '>';  p += 3; }
            else if (starts_with(p, "amp;"))  { c = '&';  p += 4; }
            else if (starts_with(p, "quot;")) { c = '"';  p += 5; }
            else if (starts_with(p, "apos;")) { c = '\''; p += 5; }
            else
            {
                return fail("unknown entity, '&' must be written as '&amp;'",
                    begin);
            }
            *out++ = c;
            return true;
        }

        ++p;
        uint32_t base = 10;
        if (*p == 'x') { base = 16; ++p; }
        uint32_t code = 0;
        char* const digits = p;
        for (;; ++p)
        {
            const uint32_t d = hex_digit(*p);
            if (d >= base) { break; }
            // stop to accumulate before overflow, it is invalid anyway.
            if (code <= 0x10FFFF) { code = code * base + d; }
        }
        if (p == digits || *p != ';')
        {
            return fail("invalid character reference", begin);
        }
        ++p;
        const bool valid = (code >= 0x20 && code < 0xD800)
            || code == '\t' || code == '\n' || code == '\r'
            || (code >= 0xE000 && code < 0xFFFE)
            || (code >= 0x10000 && code <= 0x10FFFF);
        if (!valid)
        {
            return fail("character reference is not a valid character", begin);
        }
        out += utf8_encode(code, out);
        return true;
    }

    // p is behind the open quote.
    template<char quote>
    inline bool value(char*& p, const char*& data, uint32_t& size)
    {
        using namespace eco::markup_detail;
        char* const begin = p;
        char* out = nullptr;            // null: nothing has been moved.
        for (;;)
        {
            char* const s = p;
            p = find_any<quote, '&', '<', '\t', '\n', '\0'>(p);
            if (out != nullptr)
            {
                memmove(out, s, static_cast<size_t>(p - s));
                out += p - s;
            }
            switch (*p)
            {
            case quote:
            {
                char* const end = (out != nullptr) ? out : p;
                ++p;
                *end = '\0';
                data = begin;
                size = static_cast<uint32_t>(end - begin);
                return true;
            }
            case '&':
                if (out == nullptr) { out = p; }
                if (!reference(p, out)) { return false; }
                break;
            case '\t':
            case '\n':
                if (out != nullptr) { *out++ = ' '; }
                else { *p = ' '; }
                ++p;
                break;
            case '<':
                return fail("'<' in an attribute must be written as '&lt;'", p);
            default:
                return fail("attribute value is not closed", begin - 1);
            }
        }
    }

    inline bool quoted_value(char*& p, const char*& data, uint32_t& size)
    {
        if (*p == '"')  { ++p; return value<'"'>(p, data, size); }
        if (*p == '\'') { ++p; return value<'\''>(p, data, size); }
        return fail_at("attribute value must be quoted", p);
    }

    ////////////////////////////////////////////////////////////////////////////
    // p is at "<!--".
    inline bool comment(char*& p)
    {
        using namespace eco::markup_detail;
        char* const begin = p;
        for (p += 4;; ++p)
        {
            p = find_any<'-', '\0'>(p);
            if (*p == '\0') { return fail("comment is not closed", begin); }
            if (p[1] == '-')
            {
                if (p[2] != '>')
                {
                    return fail("'--' is not allowed in a comment", p);
                }
                p += 3;
                return true;
            }
        }
    }

    // p is at "<?".
    inline bool instruction(char*& p)
    {
        using namespace eco::markup_detail;
        char* const begin = p;
        p += 2;
        char* const name = p;
        p = scan_name(p);
        if (p == name)
        {
            return fail_at("invalid name of processing instruction", p);
        }
        if (iequal(name, static_cast<size_t>(p - name), "xml"))
        {
            return fail("xml declaration must be at the start of the text",
                begin);
        }
        if (!chars.is(*p, char_table::space) && !starts_with(p, "?>"))
        {
            return fail_at("invalid name of processing instruction", p);
        }
        for (;; ++p)
        {
            p = find_any<'?', '\0'>(p);
            if (*p == '\0')
            {
                return fail("processing instruction is not closed", begin);
            }
            if (p[1] == '>')
            {
                p += 2;
                return true;
            }
        }
    }

    // [space name = "value"], it is absent if the name doesn't match.
    template<size_t N>
    inline bool pseudo_attr(char*& p, const char (&name)[N],
        const char*& data, uint32_t& size)
    {
        data = nullptr;
        char* s = p;
        skip_space(s);
        if (s == p || !eco::markup_detail::starts_with(s, name)) { return true; }
        p = s + N - 1;
        skip_space(p);
        if (*p != '=') { return fail_at("'=' is expected", p); }
        ++p;
        skip_space(p);
        return quoted_value(p, data, size);
    }

    // p is at "<?xml ".
    inline bool declaration(char*& p)
    {
        using namespace eco::markup_detail;
        const char* v = nullptr;
        uint32_t n = 0;
        p += 5;
        char* pos = p;
        if (!pseudo_attr(p, "version", v, n)) { return false; }
        bool valid = (v != nullptr && n > 2 && v[0] == '1' && v[1] == '.');
        for (uint32_t i = 2; valid && i < n; ++i)
        {
            valid = (v[i] >= '0' && v[i] <= '9');
        }
        if (!valid) { return fail("xml version must be 1.x", pos); }

        pos = p;
        if (!pseudo_attr(p, "encoding", v, n)) { return false; }
        if (v != nullptr && !iequal(v, n, "utf-8") && !iequal(v, n, "us-ascii"))
        {
            return fail("encoding is not supported, use utf-8", pos);
        }
        pos = p;
        if (!pseudo_attr(p, "standalone", v, n)) { return false; }
        if (v != nullptr && !equal(v, n, "yes") && !equal(v, n, "no"))
        {
            return fail("standalone must be yes or no", pos);
        }
        skip_space(p);
        if (!starts_with(p, "?>"))
        {
            return fail_at("invalid xml declaration", p);
        }
        p += 2;
        return true;
    }

    // "literal" behind some whitespace.
    inline bool doctype_literal(char*& p)
    {
        char* const s = p;
        skip_space(p);
        const char quote = *p;
        if (s == p || (quote != '"' && quote != '\''))
        {
            return fail_at("invalid DOCTYPE", p);
        }
        for (++p; *p != quote; ++p)
        {
            if (*p == '\0') { return fail("DOCTYPE is not closed", s); }
        }
        ++p;
        return true;
    }

    // p is at "<!DOCTYPE": it is checked and skipped.
    inline bool doctype(char*& p)
    {
        using namespace eco::markup_detail;
        p += 9;
        char* name = p;
        skip_space(name);
        p = (name == p) ? name : scan_name(name);
        if (p == name) { return fail_at("invalid DOCTYPE", p); }
        char* s = p;
        skip_space(s);
        if (s != p && starts_with(s, "SYSTEM"))
        {
            p = s + 6;
            if (!doctype_literal(p)) { return false; }
        }
        else if (s != p && starts_with(s, "PUBLIC"))
        {
            p = s + 6;
            if (!doctype_literal(p) || !doctype_literal(p)) { return false; }
        }
        skip_space(p);
        if (*p == '[')
        {
            return fail("internal subset of DOCTYPE is not supported", p);
        }
        if (*p != '>') { return fail_at("invalid DOCTYPE", p); }
        ++p;
        return true;
    }

    inline bool prolog(char*& p)
    {
        using namespace eco::markup_detail;
        if (starts_with(p, "<?xml") && chars.is(p[5], char_table::space))
        {
            if (!declaration(p)) { return false; }
        }
        for (bool has_doctype = false;;)
        {
            skip_space(p);
            if (*p != '<')
            {
                return fail(p == m_end ? "root element is missing"
                    : "text is not allowed outside of the root element", p);
            }
            if (p[1] == '?')
            {
                if (!instruction(p)) { return false; }
            }
            else if (starts_with(p, "<!--"))
            {
                if (!comment(p)) { return false; }
            }
            else if (!has_doctype && starts_with(p, "<!DOCTYPE"))
            {
                if (!doctype(p)) { return false; }
                has_doctype = true;
            }
            else
            {
                return true;
            }
        }
    }

    inline bool epilog(char*& p)
    {
        for (;;)
        {
            skip_space(p);
            if (p == m_end) { return true; }
            if (p[0] == '<' && p[1] == '?')
            {
                if (!instruction(p)) { return false; }
            }
            else if (eco::markup_detail::starts_with(p, "<!--"))
            {
                if (!comment(p)) { return false; }
            }
            else
            {
                return fail("content is not allowed behind the root element",
                    p);
            }
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // The text of an element, it may have several pieces that are separated by
    // comments, references and CDATA. The pieces are moved together.
    struct text_run
    {
        char* begin = nullptr;
        char* end = nullptr;
        bool  solid = false;            // it isn't blank.

        eco_inline_force void append(char* s, char* e)
        {
            if (begin == nullptr)
            {
                begin = s;
                end = e;
                return;
            }
            if (end != s) { memmove(end, s, static_cast<size_t>(e - s)); }
            end += e - s;
        }
    };

    static eco_inline_force void append(node_data* parent, node_data* n)
    {
        n->parent = parent;
        if (parent->last != nullptr) { parent->last->next = n; }
        else { parent->first = n; }
        parent->last = n;
    }

    inline void append_text(node_data* parent, const char* s, uint32_t size)
    {
        node_data* n = m_mem.create<node_data>();
        n->value = s;
        n->value_size = size;
        append(parent, n);
    }

    // the only text of an element is stored in the element. Text nodes are
    // created if it has both text and elements.
    inline void flush(text_run& run, node_data* parent)
    {
        if (run.begin != nullptr && (run.solid || m_keep_blank))
        {
            const uint32_t size = static_cast<uint32_t>(run.end - run.begin);
            *run.end = '\0';
            if (parent->first != nullptr)
            {
                append_text(parent, run.begin, size);
            }
            if (parent->value == nullptr)
            {
                parent->value = run.begin;
                parent->value_size = size;
            }
        }
        run = text_run();
    }

    // p is at the content of an element, stop at '<'.
    eco_inline_force bool text(char*& p, text_run& run)
    {
        using namespace eco::markup_detail;
        char* s = p;
        skip_space(p);
        if (*p == '<')
        {
            if (s != p) { run.append(s, p); }
            return true;
        }
        run.solid = true;
        for (;;)
        {
            p = find_any<'<', '&', ']', '\0'>(p);
            if (*p == '<')
            {
                run.append(s, p);
                return true;
            }
            if (*p == '&')
            {
                run.append(s, p);
                if (!reference(p, run.end)) { return false; }
                s = p;
            }
            else if (*p == ']')
            {
                if (p[1] == ']' && p[2] == '>')
                {
                    return fail("']]>' in text must be written as ']]&gt;'", p);
                }
                ++p;
            }
            else
            {
                return fail("element is not closed", p);
            }
        }
    }

    // p is at "<![CDATA[".
    inline bool cdata(char*& p, text_run& run)
    {
        using namespace eco::markup_detail;
        char* const begin = p;
        p += 9;
        for (char* const s = p;; ++p)
        {
            p = find_any<']', '\0'>(p);
            if (*p == '\0') { return fail("CDATA is not closed", begin); }
            if (p[1] == ']' && p[2] == '>')
            {
                run.append(s, p);
                run.solid = true;
                p += 3;
                return true;
            }
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // p is behind the name of the start tag, stop behind the tag.
    inline bool attributes(char*& p, node_data* n, bool& closed)
    {
        attr_data* last = nullptr;
        uint32_t count = 0;
        for (;;)
        {
            char* const s = p;
            skip_space(p);
            if (*p == '>')
            {
                ++p;
                closed = false;
                break;
            }
            if (*p == '/')
            {
                if (p[1] != '>') { return fail_at("'/>' is expected", p + 1); }
                p += 2;
                closed = true;
                break;
            }
            char* const name = p;
            p = scan_name(p);
            if (p == name) { return fail_at("invalid name of attribute", p); }
            if (s == name)
            {
                return fail("whitespace is expected in front of the attribute",
                    p);
            }
            char* const name_end = p;
            skip_space(p);
            if (*p != '=')
            {
                return fail_at("'=' is expected behind the attribute", p);
            }
            ++p;
            skip_space(p);
            attr_data* a = m_mem.create<attr_data>();
            if (!quoted_value(p, a->value, a->value_size)) { return false; }
            *name_end = '\0';
            a->name = name;
            a->name_size = static_cast<uint32_t>(name_end - name);
            if (last != nullptr) { last->next = a; }
            else { n->attrs = a; }
            last = a;
            ++count;
        }
        return count < 2 || unique(n->attrs, count);
    }

    inline bool unique(const attr_data* a, uint32_t count)
    {
        if (count <= 8)
        {
            for (; a->next != nullptr; a = a->next)
            {
                for (const attr_data* b = a->next; b != nullptr; b = b->next)
                {
                    if (a->name_size == b->name_size
                        && memcmp(a->name, b->name, a->name_size) == 0)
                    {
                        return fail("attribute is repeated", b->name);
                    }
                }
            }
            return true;
        }
        m_names.clear();
        for (; a != nullptr; a = a->next)
        {
            m_names.push_back({ a->name, a->name_size,
                static_cast<uint32_t>(a->name - m_begin) });
        }
        const eco::markup_detail::name_ref* r =
            eco::markup_detail::find_repeated(m_names.data(), m_names.size());
        return r == nullptr
            || fail("attribute is repeated", m_begin + r->pos);
    }

    // p is at the '<' of the root element, stop behind its end tag.
    inline node_data* element(char*& p)
    {
        using namespace eco::markup_detail;
        node_data* parent = nullptr;
        text_run run;
        for (;;)
        {
            // start tag.
            ++p;
            char* const name = p;
            p = scan_name(p);
            if (p == name)
            {
                fail_at("invalid name of element", p);
                return nullptr;
            }
            char* const name_end = p;
            node_data* n = m_mem.create<node_data>();
            n->name = name;
            n->name_size = static_cast<uint32_t>(name_end - name);
            if (parent != nullptr)
            {
                if (parent->first == nullptr && parent->value != nullptr)
                {
                    append_text(parent, parent->value, parent->value_size);
                }
                append(parent, n);
            }
            bool closed = false;
            if (*p == '>') { ++p; }
            else if (!attributes(p, n, closed)) { return nullptr; }
            *name_end = '\0';
            if (!closed) { parent = n; }
            else if (parent == nullptr) { return n; }

            // content and end tags, until the next start tag.
            for (;;)
            {
                if (!text(p, run)) { return nullptr; }
                const char c = p[1];
                if (c == '/')
                {
                    flush(run, parent);
                    p += 2;
                    const uint32_t size = parent->name_size;
                    if (static_cast<size_t>(m_end - p) < size
                        || memcmp(p, parent->name, size) != 0
                        || chars.is(p[size], char_table::name)
                        || static_cast<uint8_t>(p[size]) >= 0x80)
                    {
                        fail("end tag doesn't match the start tag", p);
                        return nullptr;
                    }
                    p += size;
                    skip_space(p);
                    if (*p != '>')
                    {
                        fail_at("'>' is expected", p);
                        return nullptr;
                    }
                    ++p;
                    if (parent->parent == nullptr) { return parent; }
                    parent = parent->parent;
                }
                else if (c == '!')
                {
                    if (starts_with(p, "<!--"))
                    {
                        if (!comment(p)) { return nullptr; }
                    }
                    else if (starts_with(p, "<![CDATA["))
                    {
                        if (!cdata(p, run)) { return nullptr; }
                    }
                    else
                    {
                        fail("comment or CDATA is expected behind '<!'", p);
                        return nullptr;
                    }
                }
                else if (c == '?')
                {
                    if (!instruction(p)) { return nullptr; }
                }
                else
                {
                    flush(run, parent);
                    break;
                }
            }
        }
    }

    eco::markup_detail::arena& m_mem;
    char* m_begin;
    char* m_end;
    bool  m_keep_blank;
    std::vector<eco::markup_detail::name_ref> m_names;
};
////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(detail);


////////////////////////////////////////////////////////////////////////////////
class attribute
{
public:
    inline explicit attribute(const detail::attr_data* v = nullptr) : m_data(v)
    {}

    inline bool null() const { return m_data == nullptr; }
    inline explicit operator bool() const { return !null(); }

    inline eco::string_view name() const
    {
        return null() ? eco::string_view("", 0)
            : eco::string_view(m_data->name, m_data->name_size);
    }

    inline eco::string_view value() const
    {
        return null() ? eco::string_view("", 0)
            : eco::string_view(m_data->value, m_data->value_size);
    }

    // return false if it is null, or the value isn't a type_t.
    template<typename type_t>
    inline bool get(type_t& out) const
    {
        return !null() && eco::text_to(value(), out);
    }

    // return the default value if get() is false.
    template<typename type_t>
    inline type_t as(type_t v = type_t()) const
    {
        get(v);
        return v;
    }

    inline attribute next() const
    {
        return attribute(null() ? nullptr : m_data->next);
    }

private:
    const detail::attr_data* m_data;
};


////////////////////////////////////////////////////////////////////////////////
class node
{
public:
    inline explicit node(const detail::node_data* v = nullptr) : m_data(v) {}

    inline bool null() const { return m_data == nullptr; }
    inline explicit operator bool() const { return !null(); }

    inline bool is_element() const
    {
        return !null() && m_data->name != nullptr;
    }
    inline bool is_text() const
    {
        return !null() && m_data->name == nullptr;
    }

    // it is empty if it is a text node.
    inline eco::string_view name() const
    {
        return !is_element() ? eco::string_view("", 0)
            : eco::string_view(m_data->name, m_data->name_size);
    }

    // the text of a text node, or the first text of an element.
    inline eco::string_view text() const
    {
        return (null() || m_data->value == nullptr) ? eco::string_view("", 0)
            : eco::string_view(m_data->value, m_data->value_size);
    }

    // return false if it is null, or the text isn't a type_t.
    template<typename type_t>
    inline bool get(type_t& out) const
    {
        return !null() && eco::text_to(text(), out);
    }

    // return the default value if get() is false.
    template<typename type_t>
    inline type_t as(type_t v = type_t()) const
    {
        get(v);
        return v;
    }

public:
    inline attribute first_attr() const
    {
        return attribute(null() ? nullptr : m_data->attrs);
    }

    inline attribute attr(const eco::string_view& name) const
    {
        attribute a = first_attr();
        while (!a.null() && !same(a.name(), name)) { a = a.next(); }
        return a;
    }

    inline node parent() const
    {
        return node(null() ? nullptr : m_data->parent);
    }

    // elements and texts.
    inline node first_child() const
    {
        return node(null() ? nullptr : m_data->first);
    }
    inline node next_sibling() const
    {
        return node(null() ? nullptr : m_data->next);
    }

    // the first child element with the name.
    inline node child(const eco::string_view& name) const
    {
        return first_child().find(name);
    }

    // the next element with the same name: <sink/><sink/><sink/>.
    inline node next_same() const
    {
        return is_element() ? next_sibling().find(name()) : node();
    }

public:
    // for (node n : parent): child elements, without texts.
    class iterator
    {
    public:
        inline explicit iterator(const detail::node_data* v) : m_data(v)
        {
            skip_text();
        }
        inline node operator*() const { return node(m_data); }
        inline iterator& operator++()
        {
            m_data = m_data->next;
            skip_text();
            return *this;
        }
        inline bool operator!=(const iterator& v) const
        {
            return m_data != v.m_data;
        }

    private:
        inline void skip_text()
        {
            while (m_data != nullptr && m_data->name == nullptr)
            {
                m_data = m_data->next;
            }
        }
        const detail::node_data* m_data;
    };
    inline iterator begin() const { return iterator(first_child().m_data); }
    inline iterator end() const { return iterator(nullptr); }

private:
    static inline bool same(
        const eco::string_view& a, const eco::string_view& b)
    {
        return a.size() == b.size()
            && memcmp(a.c_str(), b.c_str(), a.size()) == 0;
    }

    // the first element with the name, from this node to its siblings.
    inline node find(const eco::string_view& name) const
    {
        node n = *this;
        while (!n.null() && !(n.is_element() && same(n.name(), name)))
        {
            n = n.next_sibling();
        }
        return n;
    }

    const detail::node_data* m_data;
};


////////////////////////////////////////////////////////////////////////////////
class document
{
public:
    // the text is copied, it can be released behind parse().
    inline eco::parse_result parse(const char* text, size_t size,
        parse_flag flag = parse_flag::none)
    {
        using namespace eco::markup_detail;
        m_root = nullptr;
        m_mem.clear();
        source src;
        size_t bom = 0;
        eco::parse_result r = copy_source(text, size, bom, m_mem, src);
        if (!r) { return r; }
        detail::parser parser(m_mem, src, flag == parse_flag::keep_blank);
        m_root = parser.parse();
        if (m_root == nullptr)
        {
            return make_error(parser.error, text, size, bom,
                static_cast<size_t>(parser.error_pos - src.begin), true);
        }
        return r;
    }

    inline eco::parse_result parse(const eco::string_view& text,
        parse_flag flag = parse_flag::none)
    {
        return parse(text.c_str(), text.size(), flag);
    }

    inline eco::parse_result load_file(const char* path,
        parse_flag flag = parse_flag::none)
    {
        std::string text;
        if (!eco::markup_detail::read_file(path, text))
        {
            m_root = nullptr;
            eco::parse_result r;
            r.message = "file can't be read";
            return r;
        }
        return parse(text.data(), text.size(), flag);
    }

    // it is null if parsing failed.
    inline node root() const { return node(m_root); }

    inline document() {}
    inline document(document&& v) : m_mem(std::move(v.m_mem)), m_root(v.m_root)
    {
        v.m_root = nullptr;
    }
    inline document& operator=(document&& v)
    {
        std::swap(m_root, v.m_root);
        m_mem = std::move(v.m_mem);
        return *this;
    }

private:
    eco::markup_detail::arena m_mem;
    detail::node_data* m_root = nullptr;
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(xml);
eco_namespace_end(eco);
