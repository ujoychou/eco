#pragma once
/*******************************************************************************
@ name
yml: a strict and fast parser of the yaml 1.2 subset for config files.

@ function
    eco::yml::document doc;
    eco::parse_result r = doc.load_file("eco.yml");
    if (!r) { cout << r.text(); }           // "line 3, column 5: ..."

    eco::yml::node log = doc.root().child("logging");
    bool async = log.child("async").as<bool>(true);
    for (eco::yml::node sink : log.child("sink")) { sink.child("level"); }

@ exception
std::bad_alloc, if there is no memory.

@ note
1. Supported: block and flow collections, plain/single/double quoted scalars
   (one or more lines), literal '|' and folded '>' scalars, comments, anchors
   and aliases. A json text is also a yml text.
2. Not supported, it is always an error and never misread: tags, directives,
   more than one document, complex keys ("? "), merge keys ("<<"), empty keys,
   and anchors/aliases/collections as a key.
3. A repeated key is an error. Tabs can't be used as indentation.
4. The type of a scalar is decided by the reader: as<bool>() accepts "no", but
   country: no is still the text "no".
5. A missing node is null(), reading it is safe: key and text are empty, as()
   returns the default value. The null value of yml ("~", "null" or nothing)
   is is_null().
6. An alias is the node of its anchor, it isn't copied, so that alias bombs
   don't use memory. A node can't have an alias of itself.
7. All the texts end with '\0', and they are valid as long as the document.
8. The depth of collections is limited to max_depth.

--------------------------------------------------------------------------------
@ [2026-12-25] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/markup/markup_def.hpp>
#include <unordered_map>
#include <vector>


eco_namespace(eco);
eco_namespace(yml);
// the parser is recursive, the limit protects the stack.
static const uint32_t max_depth = 256;


eco_namespace(detail);
////////////////////////////////////////////////////////////////////////////////
enum class kind : uint8_t { null, scalar, map, seq, alias };

struct node_data
{
    const char* key = nullptr;
    const char* value = nullptr;        // scalar
    uint32_t    key_size = 0;
    uint32_t    size = 0;               // bytes of scalar, or count of children
    node_data*  first = nullptr;        // children, or the target of alias
    node_data*  last = nullptr;
    node_data*  next = nullptr;
    uint32_t    pos = 0;                // offset of the key
    kind        type = kind::null;
    bool        plain = false;          // scalar without quotes
};


////////////////////////////////////////////////////////////////////////////////
// Recursive descent parser. The names in the comments:
// column: count of chars in front of the node in its line.
// n     : column of the parent, a node must be on the right of it. -1: root.
class parser
{
public:
    const char* error = nullptr;
    const char* error_pos = nullptr;

    inline parser(eco::markup_detail::arena& mem,
        const eco::markup_detail::source& src)
        : m_mem(mem), m_begin(src.begin), m_end(src.end)
        , m_p(src.begin), m_line(src.begin)
    {}

    // return the root node, null if there is an error.
    inline node_data* parse()
    {
        node_data* root = m_mem.create<node_data>();
        if (!document(root)) { return nullptr; }
        // the char behind a text isn't needed any more.
        for (char* end : m_text_ends) { *end = '\0'; }
        return root;
    }

private:
    // where the node is.
    enum class place { root, map_value, seq_item };

    struct text
    {
        const char* data = nullptr;
        uint32_t    size = 0;
        bool        plain = false;
    };

    struct depth_guard
    {
        inline explicit depth_guard(uint32_t& v) : depth(++v) {}
        inline ~depth_guard() { --depth; }
        uint32_t& depth;
    };

    ////////////////////////////////////////////////////////////////////////////
    inline bool fail(const char* message, const char* pos)
    {
        error = message;
        error_pos = pos;
        return false;
    }
    inline bool fail(const char* message) { return fail(message, m_p); }

    static inline bool is_blank(char c) { return c == ' ' || c == '\t'; }
    static inline bool is_break(char c) { return c == '\n' || c == '\0'; }
    static inline bool is_space(char c) { return is_blank(c) || is_break(c); }
    static inline bool is_flow(char c)
    {
        return c == ',' || c == '[' || c == ']' || c == '{' || c == '}';
    }

    // "- ", "? " or ": " at p.
    static inline bool is_indicator(const char* p, char c)
    {
        return *p == c && is_space(p[1]);
    }

    // "---" or "..." at the start of a line.
    static inline bool is_marker(const char* p, char c)
    {
        return p[0] == c && p[1] == c && p[2] == c && is_space(p[3]);
    }
    static inline bool is_marker(const char* p)
    {
        return is_marker(p, '-') || is_marker(p, '.');
    }

    inline int column() const { return static_cast<int>(m_p - m_line); }

    // whether m_p is the first content of its line.
    inline bool at_head() const { return m_p == m_head; }

    // the end of the document.
    inline bool at_end() const
    {
        return *m_p == '\0' || (m_p == m_line && is_marker(m_p));
    }

    // the first char behind the blanks of this line.
    inline char* peek() const
    {
        char* p = m_p;
        while (is_blank(*p)) { ++p; }
        return p;
    }

    ////////////////////////////////////////////////////////////////////////////
    // Skip blanks, comments and lines, stop at the next content.
    inline bool skip()
    {
        for (;;)
        {
            const bool line_start = (m_p == m_line);
            while (*m_p == ' ') { ++m_p; }
            char* const tab = m_p;
            while (is_blank(*m_p)) { ++m_p; }
            if (*m_p == '#' && (m_p == m_line || is_blank(m_p[-1])))
            {
                m_p = eco::markup_detail::find_any<'\n', '\0'>(m_p);
            }
            if (*m_p == '\n')
            {
                m_line = ++m_p;
                continue;
            }
            if (*m_p == '\0')
            {
                m_head = m_p;
                return true;
            }
            m_tab = (tab != m_p);
            if (line_start)
            {
                if (m_tab)
                {
                    return fail("tab can't be used as indentation", tab);
                }
                m_head = m_p;
            }
            return true;
        }
    }

    // The same as skip() in a flow collection: the lines must be on the right
    // of the parent, except that the close bracket can be at the same column.
    inline bool skip_flow(int n)
    {
        for (bool crossed = false;;)
        {
            char* const s = m_p;
            while (*m_p == ' ') { ++m_p; }
            const int spaces = static_cast<int>(m_p - s);
            while (is_blank(*m_p)) { ++m_p; }
            if (*m_p == '#' && (m_p == m_line || is_blank(m_p[-1])))
            {
                m_p = eco::markup_detail::find_any<'\n', '\0'>(m_p);
            }
            if (*m_p == '\n')
            {
                m_line = ++m_p;
                crossed = true;
                continue;
            }
            if (*m_p == '\0')
            {
                return fail("flow collection is not closed");
            }
            if (crossed)
            {
                if (m_p == m_line && is_marker(m_p))
                {
                    return fail("flow collection is not closed");
                }
                const bool close = (*m_p == ']' || *m_p == '}');
                if (spaces <= n && !(close && spaces == n))
                {
                    return fail("bad indentation of a flow collection");
                }
            }
            return true;
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    inline bool document(node_data* root)
    {
        if (!skip()) { return false; }
        if (*m_p == '%' && m_p == m_line)
        {
            return fail("directive is not supported");
        }
        if (m_p == m_line && is_marker(m_p, '-')) { m_p += 3; }
        if (!block_node(-1, place::root, root) || !line_end()) { return false; }
        if (*m_p != '\0' && is_marker(m_p, '.'))
        {
            m_p += 3;
            if (!line_end()) { return false; }
        }
        if (*m_p == '\0') { return true; }
        return fail(is_marker(m_p, '-')
            ? "more than one document is not supported"
            : "unexpected content behind the document");
    }

    // a node must be the last content of its line.
    inline bool line_end()
    {
        if (!skip()) { return false; }
        return at_head() || fail("unexpected content behind the value");
    }

    ////////////////////////////////////////////////////////////////////////////
    // name behind '&' or '*'.
    inline bool anchor_name(std::string& name)
    {
        char* const s = ++m_p;
        while (!is_space(*m_p) && !is_flow(*m_p)) { ++m_p; }
        name.assign(s, static_cast<size_t>(m_p - s));
        return !name.empty() || fail("name of the anchor is empty");
    }

    struct anchor
    {
        node_data* node = nullptr;
        bool       open = false;        // the node is being parsed.
    };

    inline bool open_anchor(node_data* d, std::string& name)
    {
        if (!anchor_name(name)) { return false; }
        anchor& a = m_anchors[name];
        a.node = d;
        a.open = true;
        return true;
    }

    inline void close_anchor(node_data* d, const std::string& name)
    {
        anchor& a = m_anchors[name];
        // the name may have been used again by a child.
        if (a.node == d) { a.open = false; }
    }

    inline bool alias(node_data* d)
    {
        char* const s = m_p;
        std::string name;
        if (!anchor_name(name)) { return false; }
        auto it = m_anchors.find(name);
        if (it == m_anchors.end()) { return fail("anchor is not defined", s); }
        if (it->second.open)
        {
            return fail("alias is in the node of its anchor", s);
        }
        node_data* target = it->second.node;
        d->type = kind::alias;
        d->first = (target->type == kind::alias) ? target->first : target;
        return true;
    }

    ////////////////////////////////////////////////////////////////////////////
    static inline void set_scalar(node_data* d, const text& t)
    {
        d->type = kind::scalar;
        d->value = t.data;
        d->size = t.size;
        d->plain = t.plain;
    }

    inline bool set_key(node_data* d, const text& t, const char* pos)
    {
        if (t.plain && eco::markup_detail::equal(t.data, t.size, "<<"))
        {
            return fail("merge key '<<' is not supported", pos);
        }
        d->key = t.data;
        d->key_size = t.size;
        d->pos = static_cast<uint32_t>(pos - m_begin);
        return true;
    }

    static inline void append(node_data* parent, node_data* d)
    {
        if (parent->last != nullptr) { parent->last->next = d; }
        else { parent->first = d; }
        parent->last = d;
        ++parent->size;
    }

    inline bool unique_keys(const node_data* map)
    {
        if (map->size < 2) { return true; }
        m_names.clear();
        for (const node_data* d = map->first; d != nullptr; d = d->next)
        {
            m_names.push_back({ d->key, d->key_size, d->pos });
        }
        const eco::markup_detail::name_ref* r =
            eco::markup_detail::find_repeated(m_names.data(), m_names.size());
        return r == nullptr || fail("key is repeated", m_begin + r->pos);
    }

    // text in the source, '\0' is written behind it at last.
    inline void set_source(text& t, char* s, char* e)
    {
        t.data = s;
        t.size = static_cast<uint32_t>(e - s);
        m_text_ends.push_back(e);
    }

    // text in m_buff.
    inline void set_buffer(text& t)
    {
        t.data = m_mem.copy(m_buff.data(), m_buff.size());
        t.size = static_cast<uint32_t>(m_buff.size());
    }

    ////////////////////////////////////////////////////////////////////////////
    // the error of the features that can't be in front of a key.
    inline bool check_key_start()
    {
        switch (*m_p)
        {
        case '&': return fail("anchor of a key is not supported, "
            "put the anchor of a map in the line above");
        case '*': return fail("alias as a key is not supported");
        case '!': return fail("tag is not supported");
        case '[':
        case '{': return fail("collection as a key is not supported");
        case '?':
            if (is_space(m_p[1]))
            {
                return fail("complex key '? ' is not supported");
            }
            break;
        case ':':
            if (is_space(m_p[1])) { return fail("empty key is not supported"); }
            break;
        }
        return true;
    }

    template<bool flow>
    inline bool check_plain_start()
    {
        switch (*m_p)
        {
        case '-':
        case '?':
        case ':':
            if (!is_space(m_p[1]) && !(flow && is_flow(m_p[1])))
            {
                return true;
            }
            return fail("unexpected indicator, a text like this must be quoted");
        case ',': case '[': case ']': case '{': case '}': case '#': case '&':
        case '*': case '!': case '|': case '>': case '%': case '@': case '`':
        case '"': case '\'':
            return fail("a text can't start with this character, quote it");
        }
        return true;
    }

    // Scan a plain scalar in this line, return the end of the text, m_p stops
    // at ": ", " #", the end of line, or a flow indicator.
    template<bool flow>
    eco_inline_force char* plain_line()
    {
        using namespace eco::markup_detail;
        char* const s = m_p;
        for (;; ++m_p)
        {
            if (flow)
            {
                m_p = find_any<':', '#', '\n', '\0', ',', '[', ']', '{', '}'>(
                    m_p);
            }
            else
            {
                m_p = find_any<':', '#', '\n', '\0'>(m_p);
            }
            if (*m_p == ':')
            {
                if (is_space(m_p[1]) || (flow && is_flow(m_p[1]))) { break; }
            }
            else if (*m_p == '#')
            {
                if (m_p != s && is_blank(m_p[-1])) { break; }
            }
            else
            {
                break;
            }
        }
        char* e = m_p;
        while (e > s && is_blank(e[-1])) { --e; }
        return e;
    }

    // The first line [s, e) is parsed, append the other lines.
    template<bool flow>
    inline bool plain_lines(int n, char* s, char* e, text& t)
    {
        t.plain = true;
        bool joined = false;
        while (*m_p == '\n')
        {
            // find the next line that isn't empty.
            size_t empty = 0;
            char* line = m_p + 1;
            char* p = line;
            int spaces = 0;
            for (;; ++empty)
            {
                while (*p == ' ') { ++p; }
                spaces = static_cast<int>(p - line);
                while (is_blank(*p)) { ++p; }
                if (*p != '\n') { break; }
                line = ++p;
            }
            if (*p == '\0' || *p == '#' || spaces <= n
                || (p == line && is_marker(p)))
            {
                break;
            }
            if (flow && (is_flow(*p) || (*p == ':'
                && (is_space(p[1]) || is_flow(p[1])))))
            {
                break;
            }
            if (!joined)
            {
                m_buff.assign(s, static_cast<size_t>(e - s));
                joined = true;
            }
            if (empty == 0) { m_buff += ' '; }
            else { m_buff.append(empty, '\n'); }
            m_line = line;
            m_p = p;
            char* const end = plain_line<flow>();
            m_buff.append(p, static_cast<size_t>(end - p));
            if (!flow && *m_p == ':')
            {
                return fail("a map is not allowed here, check the indentation "
                    "or quote the text");
            }
        }
        if (joined) { set_buffer(t); }
        else { set_source(t, s, e); }
        return true;
    }

    ////////////////////////////////////////////////////////////////////////////
    // m_p is at the '\n' of a quoted scalar: join the next line. The blanks
    // around the line break are removed, but the first "keep" chars are kept.
    inline bool quoted_break(int n, size_t& keep, bool escaped)
    {
        size_t empty = 0;
        int spaces = 0;
        for (;; ++empty)
        {
            m_line = ++m_p;
            if (is_marker(m_p))
            {
                return fail("document marker in a quoted text");
            }
            while (*m_p == ' ') { ++m_p; }
            spaces = column();
            while (is_blank(*m_p)) { ++m_p; }
            if (*m_p != '\n') { break; }
        }
        if (*m_p != '\0' && spaces <= n)
        {
            return fail("bad indentation of a quoted text");
        }
        if (!escaped)
        {
            size_t size = m_buff.size();
            while (size > keep && is_blank(m_buff[size - 1])) { --size; }
            m_buff.resize(size);
            if (empty == 0) { m_buff += ' '; }
        }
        m_buff.append(empty, '\n');
        keep = m_buff.size();
        return true;
    }

    inline bool hex(uint32_t count, uint32_t& code)
    {
        code = 0;
        for (uint32_t i = 0; i < count; ++i, ++m_p)
        {
            const uint32_t d = eco::markup_detail::hex_digit(*m_p);
            if (d == 16) { return fail("invalid hex digit of an escape"); }
            code = (code << 4) | d;
        }
        return true;
    }

    // m_p is at '\\', and it isn't the end of line.
    inline bool escape()
    {
        char* const s = m_p++;
        uint32_t code = 0;
        switch (*m_p++)
        {
        case '0':  code = 0;      break;
        case 'a':  code = 0x07;   break;
        case 'b':  code = 0x08;   break;
        case 't':
        case '\t': code = '\t';   break;
        case 'n':  code = '\n';   break;
        case 'v':  code = 0x0B;   break;
        case 'f':  code = 0x0C;   break;
        case 'r':  code = '\r';   break;
        case 'e':  code = 0x1B;   break;
        case ' ':  code = ' ';    break;
        case '"':  code = '"';    break;
        case '/':  code = '/';    break;
        case '\\': code = '\\';   break;
        case 'N':  code = 0x85;   break;
        case '_':  code = 0xA0;   break;
        case 'L':  code = 0x2028; break;
        case 'P':  code = 0x2029; break;
        case 'x':  if (!hex(2, code)) { return false; } break;
        case 'U':  if (!hex(8, code)) { return false; } break;
        case 'u':
            if (!hex(4, code)) { return false; }
            // surrogate pair of json.
            if (code >= 0xD800 && code < 0xDC00
                && m_p[0] == '\\' && m_p[1] == 'u')
            {
                uint32_t low = 0;
                m_p += 2;
                if (!hex(4, low)) { return false; }
                code = (low >= 0xDC00 && low < 0xE000)
                    ? 0x10000 + ((code - 0xD800) << 10) + (low - 0xDC00)
                    : 0xD800;
            }
            break;
        default:
            return fail("unknown escape, '\\' must be written as '\\\\'", s);
        }
        if (code > 0x10FFFF || (code >= 0xD800 && code < 0xE000))
        {
            return fail("escape is not a valid character", s);
        }
        char utf8[4];
        m_buff.append(utf8, eco::markup_detail::utf8_encode(code, utf8));
        return true;
    }

    // m_p is at the open quote, stop behind the close quote.
    template<char quote>
    inline bool quoted(int n, text& t)
    {
        using namespace eco::markup_detail;
        // '\\' is a normal char in single quotes.
        const char slash = (quote == '"') ? '\\' : '\'';
        char* const open = m_p++;
        char* s = m_p;
        m_p = find_any<quote, (quote == '"' ? '\\' : '\''), '\n', '\0'>(m_p);
        if (*m_p == quote && (quote == '"' || m_p[1] != quote))
        {
            set_source(t, s, m_p);
            ++m_p;
            return true;
        }

        m_buff.assign(s, static_cast<size_t>(m_p - s));
        size_t keep = 0;
        for (;;)
        {
            if (*m_p == quote)
            {
                if (quote == '"' || m_p[1] != quote)
                {
                    ++m_p;
                    set_buffer(t);
                    return true;
                }
                m_buff += quote;
                m_p += 2;
            }
            else if (*m_p == '\n')
            {
                if (!quoted_break(n, keep, false)) { return false; }
            }
            else if (*m_p == slash)
            {
                if (m_p[1] == '\n')
                {
                    ++m_p;
                    if (!quoted_break(n, keep, true)) { return false; }
                }
                else
                {
                    if (!escape()) { return false; }
                    keep = m_buff.size();
                }
            }
            else
            {
                return fail("quoted text is not closed", open);
            }
            s = m_p;
            m_p = find_any<quote, (quote == '"' ? '\\' : '\''), '\n', '\0'>(
                m_p);
            m_buff.append(s, static_cast<size_t>(m_p - s));
        }
    }

    inline bool quoted(int n, text& t)
    {
        return (*m_p == '"') ? quoted<'"'>(n, t) : quoted<'\''>(n, t);
    }

    ////////////////////////////////////////////////////////////////////////////
    // m_p is at '|' or '>', stop at the start of the line behind the text.
    inline bool block_scalar(int n, text& t)
    {
        using namespace eco::markup_detail;
        const bool folded = (*m_p++ == '>');
        char chomp = 0;
        int indent = 0;
        for (;; ++m_p)
        {
            if ((*m_p == '+' || *m_p == '-') && chomp == 0) { chomp = *m_p; }
            else if (*m_p >= '1' && *m_p <= '9' && indent == 0)
            {
                indent = *m_p - '0';
            }
            else { break; }
        }
        char* const header = peek();
        if (*header == '#' && header != m_p)
        {
            m_p = find_any<'\n', '\0'>(header);
        }
        else
        {
            m_p = header;
        }
        if (!is_break(*m_p)) { return fail("invalid header of a block text"); }
        if (*m_p == '\n') { m_line = ++m_p; }

        if (indent != 0) { indent += (n < 0) ? 0 : n; }
        else if (!detect_indent(n, indent)) { return false; }

        m_buff.clear();
        size_t empty = 0;               // empty lines in front of this line
        bool has_text = false;
        bool has_break = false;         // the last line is ended by '\n'
        bool last_blank = false;        // the last line starts with blank
        for (;;)
        {
            char* p = m_p;
            while (p - m_p < indent && *p == ' ') { ++p; }
            if (*p == '\n')
            {
                ++empty;
                m_line = m_p = p + 1;
                continue;
            }
            if (*p == '\0')
            {
                m_p = p;
                break;
            }
            if (p - m_p < indent || (p == m_line && is_marker(p))) { break; }

            const bool blank = is_blank(*p);
            if (has_text)
            {
                if (!folded || blank || last_blank) { m_buff += '\n'; }
                else if (empty == 0) { m_buff += ' '; }
            }
            m_buff.append(empty, '\n');
            char* const e = find_any<'\n', '\0'>(p);
            m_buff.append(p, static_cast<size_t>(e - p));
            has_text = true;
            last_blank = blank;
            empty = 0;
            has_break = (*e == '\n');
            m_p = e;
            if (!has_break) { break; }
            m_line = ++m_p;
        }
        if (chomp != '-' && has_text && has_break) { m_buff += '\n'; }
        if (chomp == '+') { m_buff.append(empty, '\n'); }
        set_buffer(t);
        return true;
    }

    // the indentation of a block text is that of its first line.
    inline bool detect_indent(int n, int& indent)
    {
        int longest = 0;
        for (char* p = m_p;;)
        {
            char* const s = p;
            while (*p == ' ') { ++p; }
            const int spaces = static_cast<int>(p - s);
            if (*p == '\n')
            {
                if (spaces > longest) { longest = spaces; }
                ++p;
                continue;
            }
            if (*p == '\0' || spaces <= n || (p == s && is_marker(p)))
            {
                // there is no text: all the lines are empty.
                indent = std::max(longest, n + 1);
                if (*p == '\0') { indent = std::max(indent, spaces); }
                return true;
            }
            if (longest > spaces)
            {
                return fail("empty line has more spaces than the first line "
                    "of the block text", p);
            }
            indent = spaces;
            return true;
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // Parse the node behind "- ", "key:", "---", or at the start.
    inline bool block_node(int n, place where, node_data* d)
    {
        depth_guard guard(m_depth);
        if (m_depth > max_depth) { return fail("too many levels"); }
        if (!skip()) { return false; }
        if (is_absent(n, where)) { return true; }
        if (*m_p != '&') { return block_content(n, where, false, d); }

        std::string name;
        if (!open_anchor(d, name)) { return false; }
        if (!is_space(*m_p)) { return fail("invalid name of the anchor"); }
        if (!skip()) { return false; }
        if (!is_absent(n, where) && !block_content(n, where, true, d))
        {
            return false;
        }
        close_anchor(d, name);
        return true;
    }

    // "key:" without value. A sequence can be at the same column as its key.
    inline bool is_absent(int n, place where) const
    {
        if (at_end()) { return true; }
        return at_head() && column() <= n && !(where == place::map_value
            && column() == n && is_indicator(m_p, '-'));
    }

    inline bool block_content(int n, place where, bool anchored, node_data* d)
    {
        // a block collection starts in a new line, or behind "- ".
        const bool can_block = at_head()
            || (where == place::seq_item && !anchored && !m_tab);
        const int col = column();
        char* const s = m_p;
        char* const line = m_line;
        text t;
        switch (*m_p)
        {
        case '-':
            if (is_indicator(m_p, '-'))
            {
                return can_block ? block_seq(col, col == n, d)
                    : fail("a sequence is not allowed here");
            }
            break;
        case '?':
            if (is_indicator(m_p, '?')) { return check_key_start(); }
            break;
        case ':':
            if (is_indicator(m_p, ':')) { return check_key_start(); }
            break;
        case '!':
            return check_key_start();
        case '&':
            // "&a" in the line above is the anchor of the map, so that this
            // one is the anchor of its first key.
            return at_head() ? check_key_start()
                : fail("a node can't have two anchors");
        case '*':
            if (anchored)
            {
                return at_head() ? check_key_start()
                    : fail("an alias can't have an anchor");
            }
            if (!alias(d)) { return false; }
            return !is_indicator(peek(), ':')
                || fail("alias as a key is not supported", s);
        case '|':
        case '>':
            if (!block_scalar(n, t)) { return false; }
            set_scalar(d, t);
            return true;
        case '[':
        case '{':
            if (!flow_collection(n, d)) { return false; }
            return !is_indicator(peek(), ':')
                || fail("collection as a key is not supported", s);
        case '"':
        case '\'':
            if (!quoted(n, t)) { return false; }
            if (is_indicator(peek(), ':'))
            {
                if (line != m_line) { return fail("key must be in a line", s); }
                m_p = peek();
                return first_key(can_block, anchored, col, t, s, d);
            }
            set_scalar(d, t);
            return true;
        }

        if (!check_plain_start<false>()) { return false; }
        char* const e = plain_line<false>();
        if (*m_p == ':')
        {
            t.plain = true;
            set_source(t, s, e);
            return first_key(can_block, anchored, col, t, s, d);
        }
        if (!plain_lines<false>(n, s, e, t)) { return false; }
        set_scalar(d, t);
        return true;
    }

    inline bool first_key(bool can_block, bool anchored, int col,
        const text& key, char* pos, node_data* map)
    {
        if (!can_block)
        {
            return fail(anchored ? "anchor of a key is not supported, "
                "put the anchor of a map in the line above"
                : "a map is not allowed here, check the indentation "
                "or quote the text", pos);
        }
        node_data* d = m_mem.create<node_data>();
        return set_key(d, key, pos) && block_map(col, d, map);
    }

    // m_p is at '-'.
    inline bool block_seq(int col, bool same_column, node_data* seq)
    {
        seq->type = kind::seq;
        for (;;)
        {
            ++m_p;
            node_data* d = m_mem.create<node_data>();
            if (!block_node(col, place::seq_item, d)) { return false; }
            append(seq, d);
            if (!line_end()) { return false; }
            if (at_end() || column() < col) { return true; }
            if (column() > col) { return fail("bad indentation of a sequence"); }
            if (!is_indicator(m_p, '-'))
            {
                // it is the next key of the parent map.
                return same_column || fail("'- ' is expected in a sequence");
            }
        }
    }

    // m_p is at the ':' behind the first key.
    inline bool block_map(int col, node_data* d, node_data* map)
    {
        map->type = kind::map;
        for (;;)
        {
            ++m_p;
            if (!block_node(col, place::map_value, d)) { return false; }
            append(map, d);
            if (!line_end()) { return false; }
            if (at_end() || column() < col) { return unique_keys(map); }
            if (column() > col) { return fail("bad indentation of a map"); }

            // next key.
            char* const s = m_p;
            char* const line = m_line;
            text t;
            if (!check_key_start()) { return false; }
            if (*m_p == '"' || *m_p == '\'')
            {
                if (!quoted(col, t)) { return false; }
                if (line != m_line) { return fail("key must be in a line", s); }
                m_p = peek();
            }
            else
            {
                if (!check_plain_start<false>()) { return false; }
                t.plain = true;
                set_source(t, s, plain_line<false>());
            }
            if (!is_indicator(m_p, ':'))
            {
                return fail("': ' is expected behind the key");
            }
            d = m_mem.create<node_data>();
            if (!set_key(d, t, s)) { return false; }
        }
    }

    ////////////////////////////////////////////////////////////////////////////
    // m_p is at '[' or '{', stop behind the close bracket.
    inline bool flow_collection(int n, node_data* d)
    {
        depth_guard guard(m_depth);
        if (m_depth > max_depth) { return fail("too many levels"); }
        const bool is_map = (*m_p == '{');
        const char close = is_map ? '}' : ']';
        d->type = is_map ? kind::map : kind::seq;
        ++m_p;
        for (;;)
        {
            if (!skip_flow(n)) { return false; }
            if (*m_p == close)
            {
                ++m_p;
                return !is_map || unique_keys(d);
            }
            if (*m_p == ',') { return fail("value is expected before ','"); }
            node_data* item = m_mem.create<node_data>();
            if (!(is_map ? flow_entry(n, item) : flow_item(n, item)))
            {
                return false;
            }
            append(d, item);
            if (!skip_flow(n)) { return false; }
            if (*m_p == ',') { ++m_p; }
            else if (*m_p != close)
            {
                return fail(is_map ? "',' or '}' is expected"
                    : "',' or ']' is expected");
            }
        }
    }

    inline bool flow_scalar(int n, text& t)
    {
        if (*m_p == '"' || *m_p == '\'') { return quoted(n, t); }
        if (!check_plain_start<true>()) { return false; }
        char* const s = m_p;
        char* const e = plain_line<true>();
        return plain_lines<true>(n, s, e, t);
    }

    // m_p is behind the key: [: value].
    inline bool flow_value(int n, node_data* d)
    {
        ++m_p;
        if (!skip_flow(n)) { return false; }
        return is_flow_end() || flow_node(n, d);
    }

    inline bool is_flow_end() const
    {
        return *m_p == ',' || *m_p == ']' || *m_p == '}';
    }

    // key: value of {}.
    inline bool flow_entry(int n, node_data* d)
    {
        char* const s = m_p;
        text t;
        if (!check_key_start() || !flow_scalar(n, t) || !set_key(d, t, s)
            || !skip_flow(n))
        {
            return false;
        }
        return *m_p != ':' || flow_value(n, d);
    }

    // value of [], or a map of one entry: [a: 1, b: 2].
    inline bool flow_item(int n, node_data* d)
    {
        char* const s = m_p;
        char* const line = m_line;
        if (*m_p == '?' || *m_p == ':')
        {
            if (!check_key_start()) { return false; }
        }
        if (!flow_node(n, d) || !skip_flow(n)) { return false; }
        if (*m_p != ':') { return true; }
        if (d->type != kind::scalar || *s == '&')
        {
            m_p = s;
            return check_key_start();
        }
        if (line != m_line) { return fail("key must be in a line", s); }

        text t;
        t.data = d->value;
        t.size = d->size;
        t.plain = d->plain;
        node_data* entry = m_mem.create<node_data>();
        if (!set_key(entry, t, s) || !flow_value(n, entry)) { return false; }
        *d = node_data();
        d->type = kind::map;
        append(d, entry);
        return true;
    }

    inline bool flow_node(int n, node_data* d)
    {
        if (*m_p != '&') { return flow_content(n, d); }
        std::string name;
        if (!open_anchor(d, name) || !skip_flow(n)) { return false; }
        if (*m_p == '&') { return fail("a node can't have two anchors"); }
        if (*m_p == '*') { return fail("an alias can't have an anchor"); }
        if (!is_flow_end() && !flow_content(n, d)) { return false; }
        close_anchor(d, name);
        return true;
    }

    inline bool flow_content(int n, node_data* d)
    {
        switch (*m_p)
        {
        case '[':
        case '{': return flow_collection(n, d);
        case '*': return alias(d);
        case '!': return fail("tag is not supported");
        }
        text t;
        if (!flow_scalar(n, t)) { return false; }
        set_scalar(d, t);
        return true;
    }

private:
    eco::markup_detail::arena& m_mem;
    char*    m_begin;
    char*    m_end;
    char*    m_p;                       // current char
    char*    m_line;                    // start of the current line
    char*    m_head = nullptr;          // first content of the current line
    bool     m_tab = false;             // skip() passed a tab
    uint32_t m_depth = 0;
    std::string m_buff;
    std::vector<char*> m_text_ends;
    std::vector<eco::markup_detail::name_ref> m_names;
    std::unordered_map<std::string, anchor> m_anchors;
};
////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(detail);


////////////////////////////////////////////////////////////////////////////////
class node
{
public:
    // "entry" has the key and the next node, "data" has the value: they are
    // different if the node is an alias.
    inline explicit node(const detail::node_data* entry = nullptr)
        : m_entry(entry), m_data(entry)
    {
        if (entry != nullptr && entry->type == detail::kind::alias)
        {
            m_data = entry->first;
        }
    }

    // the node doesn't exist.
    inline bool null() const { return m_data == nullptr; }
    inline explicit operator bool() const { return !null(); }

    inline bool is_map() const { return is(detail::kind::map); }
    inline bool is_seq() const { return is(detail::kind::seq); }
    inline bool is_scalar() const
    {
        return is(detail::kind::scalar) && !is_null();
    }
    // the node exists, and its value is null: "key:", "key: ~", "key: null".
    inline bool is_null() const
    {
        using eco::markup_detail::equal;
        if (null()) { return false; }
        if (m_data->type == detail::kind::null) { return true; }
        const char* s = m_data->value;
        const uint32_t n = m_data->size;
        return m_data->type == detail::kind::scalar && m_data->plain
            && (equal(s, n, "~") || equal(s, n, "null")
                || equal(s, n, "Null") || equal(s, n, "NULL"));
    }

    // key of the node, if its parent is a map.
    inline eco::string_view key() const
    {
        return (null() || m_entry->key == nullptr) ? eco::string_view("", 0)
            : eco::string_view(m_entry->key, m_entry->key_size);
    }

    // text of the scalar, as it is written: "~" is "~".
    inline eco::string_view text() const
    {
        return !is(detail::kind::scalar) ? eco::string_view("", 0)
            : eco::string_view(m_data->value, m_data->size);
    }

    // return false if it isn't a scalar, or the text isn't a type_t.
    template<typename type_t>
    inline bool get(type_t& out) const
    {
        return is_scalar() && eco::text_to(text(), out);
    }

    // return the default value if get() is false.
    template<typename type_t>
    inline type_t as(type_t v = type_t()) const
    {
        get(v);
        return v;
    }

public:
    // count of the children.
    inline uint32_t size() const
    {
        return (is_map() || is_seq()) ? m_data->size : 0;
    }

    inline node first_child() const
    {
        return node((is_map() || is_seq()) ? m_data->first : nullptr);
    }
    inline node next_sibling() const
    {
        return node(null() ? nullptr : m_entry->next);
    }

    // child of a map.
    inline node child(const eco::string_view& key) const
    {
        node n = is_map() ? first_child() : node();
        while (!n.null() && !(n.m_entry->key_size == key.size()
            && memcmp(n.m_entry->key, key.c_str(), key.size()) == 0))
        {
            n = n.next_sibling();
        }
        return n;
    }

    // child of a map or a sequence.
    inline node at(uint32_t index) const
    {
        node n = first_child();
        for (; index > 0 && !n.null(); --index) { n = n.next_sibling(); }
        return n;
    }

public:
    // for (node n : parent)
    class iterator
    {
    public:
        inline explicit iterator(const detail::node_data* v) : m_data(v) {}
        inline node operator*() const { return node(m_data); }
        inline iterator& operator++()
        {
            m_data = m_data->next;
            return *this;
        }
        inline bool operator!=(const iterator& v) const
        {
            return m_data != v.m_data;
        }

    private:
        const detail::node_data* m_data;
    };
    inline iterator begin() const { return iterator(first_child().m_entry); }
    inline iterator end() const { return iterator(nullptr); }

private:
    inline bool is(detail::kind v) const
    {
        return !null() && m_data->type == v;
    }

    const detail::node_data* m_entry;
    const detail::node_data* m_data;
};


////////////////////////////////////////////////////////////////////////////////
class document
{
public:
    // the text is copied, it can be released behind parse().
    inline eco::parse_result parse(const char* text, size_t size)
    {
        using namespace eco::markup_detail;
        m_root = nullptr;
        m_mem.clear();
        source src;
        size_t bom = 0;
        eco::parse_result r = copy_source(text, size, bom, m_mem, src);
        if (!r) { return r; }
        detail::parser parser(m_mem, src);
        m_root = parser.parse();
        if (m_root == nullptr)
        {
            return make_error(parser.error, text, size, bom,
                static_cast<size_t>(parser.error_pos - src.begin), true);
        }
        return r;
    }

    inline eco::parse_result parse(const eco::string_view& text)
    {
        return parse(text.c_str(), text.size());
    }

    inline eco::parse_result load_file(const char* path)
    {
        std::string text;
        if (!eco::markup_detail::read_file(path, text))
        {
            m_root = nullptr;
            eco::parse_result r;
            r.message = "file can't be read";
            return r;
        }
        return parse(text.data(), text.size());
    }

    // it is null() if parsing failed, is_null() if the text is empty.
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
eco_namespace_end(yml);
eco_namespace_end(eco);
