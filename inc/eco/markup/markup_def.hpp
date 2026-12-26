#pragma once
/*******************************************************************************
@ name
markup_def: the common parts of the xml parser and the yml parser.

@ function
1. parse_result: the result of parsing, with line and column of the error.
2. text_to: cast the text of a node to bool/integer/float/string.
3. markup_detail: memory arena, simd scan, utf-8 check.

@ exception
std::bad_alloc, if there is no memory.

@ note
The text is copied into the arena, with "\r\n" and "\r" replaced by "\n", and
with zeros behind it. '\0' isn't a valid char of the text, so that it is the
sentinel of all the scans, and a scan can load 16 bytes at any char.

--------------------------------------------------------------------------------
@ [2026-12-25] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/cast/cast_double.hpp>
#include <eco/cast/cast_integer.hpp>
#include <eco/string/string_view.hpp>
#include <algorithm>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <limits>
#include <new>
#include <string>
#include <type_traits>
#include <utility>
#if defined(__SSE2__) || defined(_M_X64)
#   define eco_markup_sse2
#   include <emmintrin.h>
#   if defined(_MSC_VER)
#       include <intrin.h>
#   endif
#endif


eco_namespace(eco);
////////////////////////////////////////////////////////////////////////////////
// result of parsing: line and column start from 1, column counts the utf-8
// characters, offset is the bytes in front of the error.
struct parse_result
{
    const char* message = nullptr;      // static text, null if success.
    uint32_t    offset  = 0;
    uint32_t    line    = 0;
    uint32_t    column  = 0;

    inline bool ok() const { return message == nullptr; }
    inline explicit operator bool() const { return ok(); }

    // "line 3, column 5: message"
    inline std::string text() const
    {
        if (ok()) { return std::string(); }
        if (line == 0) { return message; }
        return "line " + std::to_string(line) + ", column "
            + std::to_string(column) + ": " + message;
    }
};


eco_namespace(markup_detail);
////////////////////////////////////////////////////////////////////////////////
// Monotonic memory of one document: nodes and texts are released together.
class arena
{
    eco_noncopyable(arena);
public:
    inline arena() {}
    inline ~arena() { release(nullptr); }

    inline arena(arena&& v) { swap(v); }
    inline arena& operator=(arena&& v) { swap(v); return *this; }

    // keep the largest chunk for the next document.
    inline void clear()
    {
        if (m_head == nullptr) { return; }
        chunk* keep = m_head;
        for (chunk* c = m_head; c != nullptr; c = c->next)
        {
            if (c->size > keep->size) { keep = c; }
        }
        release(keep);
        keep->next = nullptr;
        m_head = keep;
        m_pos = reinterpret_cast<char*>(keep + 1);
        m_end = m_pos + keep->size;
    }

    // the next "size" bytes are in one chunk.
    inline void reserve(size_t size)
    {
        if (static_cast<size_t>(m_end - m_pos) < size) { grow(size); }
    }

    inline char* alloc(size_t size)
    {
        size = (size + 7) & ~static_cast<size_t>(7);
        if (eco_unlikely(static_cast<size_t>(m_end - m_pos) < size))
        {
            grow(size);
        }
        char* p = m_pos;
        m_pos += size;
        return p;
    }

    template<typename type_t>
    inline type_t* create()
    {
        static_assert(std::is_trivially_destructible<type_t>::value, "");
        return new (alloc(sizeof(type_t))) type_t();
    }

    // copy a text and append '\0'.
    inline const char* copy(const char* text, size_t size)
    {
        char* p = alloc(size + 1);
        memcpy(p, text, size);
        p[size] = '\0';
        return p;
    }

private:
    struct chunk
    {
        chunk* next;
        size_t size;
    };

    inline void swap(arena& v)
    {
        std::swap(m_head, v.m_head);
        std::swap(m_pos, v.m_pos);
        std::swap(m_end, v.m_end);
    }

    eco_inline_never void grow(size_t size)
    {
        size_t need = (m_head != nullptr) ? m_head->size * 2 : 4096;
        if (need > max_chunk) { need = max_chunk; }
        if (need < size) { need = size; }
        chunk* c = static_cast<chunk*>(malloc(sizeof(chunk) + need));
        if (c == nullptr) { throw std::bad_alloc(); }
        c->next = m_head;
        c->size = need;
        m_head = c;
        m_pos = reinterpret_cast<char*>(c + 1);
        m_end = m_pos + need;
    }

    inline void release(chunk* keep)
    {
        for (chunk* c = m_head; c != nullptr;)
        {
            chunk* next = c->next;
            if (c != keep) { free(c); }
            c = next;
        }
    }

    static const size_t max_chunk = 4u << 20;
    chunk* m_head = nullptr;
    char*  m_pos = nullptr;
    char*  m_end = nullptr;
};


////////////////////////////////////////////////////////////////////////////////
// count of the zeros behind the text.
static const uint32_t padding = 32;

inline uint32_t lowest_bit(uint32_t v)
{
#if defined(_MSC_VER) && !defined(__clang__)
    unsigned long i = 0;
    _BitScanForward(&i, v);
    return static_cast<uint32_t>(i);
#else
    return static_cast<uint32_t>(__builtin_ctz(v));
#endif
}

// find the first char that is one of cs, '\0' must be one of them.
template<char... cs>
eco_inline_force char* find_any(char* p)
{
#ifdef eco_markup_sse2
    for (;; p += 16)
    {
        const __m128i x = _mm_loadu_si128(reinterpret_cast<__m128i*>(p));
        __m128i m = _mm_setzero_si128();
        ((m = _mm_or_si128(m, _mm_cmpeq_epi8(x, _mm_set1_epi8(cs)))), ...);
        const uint32_t bits = static_cast<uint32_t>(_mm_movemask_epi8(m));
        if (bits != 0) { return p + lowest_bit(bits); }
    }
#else
    for (; !((*p == cs) || ...); ++p) {}
    return p;
#endif
}

// ascii text equal, ignore case: b is lower case.
inline bool iequal_n(const char* a, const char* b, size_t size)
{
    for (size_t i = 0; i < size; ++i)
    {
        const char c = (a[i] >= 'A' && a[i] <= 'Z')
            ? static_cast<char>(a[i] | 0x20) : a[i];
        if (c != b[i]) { return false; }
    }
    return true;
}

template<size_t N>
inline bool iequal(const char* a, size_t size, const char (&b)[N])
{
    return size == N - 1 && iequal_n(a, b, N - 1);
}

template<size_t N>
inline bool equal(const char* a, size_t size, const char (&b)[N])
{
    return size == N - 1 && memcmp(a, b, N - 1) == 0;
}

// whether the text at p starts with b. The compare stops at '\0'.
template<size_t N>
inline bool starts_with(const char* p, const char (&b)[N])
{
    return strncmp(p, b, N - 1) == 0;
}


////////////////////////////////////////////////////////////////////////////////
// decode a character of [p, e), return its bytes, 0 if it is invalid:
// overlong form, surrogate, or more than U+10FFFF.
inline uint32_t utf8_decode(const char* p, const char* e, uint32_t& code)
{
    const size_t left = static_cast<size_t>(e - p);
    const uint8_t* s = reinterpret_cast<const uint8_t*>(p);
    if (left == 0) { return 0; }
    const uint32_t c = s[0];
    if (c < 0x80)
    {
        code = c;
        return 1;
    }
    if (c >= 0xE0 && c < 0xF0)
    {
        if (left < 3 || (s[1] & 0xC0) != 0x80 || (s[2] & 0xC0) != 0x80)
        {
            return 0;
        }
        code = ((c & 0x0F) << 12) | ((s[1] & 0x3Fu) << 6) | (s[2] & 0x3Fu);
        return (code < 0x800 || (code >= 0xD800 && code < 0xE000)) ? 0 : 3;
    }
    if (c >= 0xC2 && c < 0xE0)
    {
        if (left < 2 || (s[1] & 0xC0) != 0x80) { return 0; }
        code = ((c & 0x1F) << 6) | (s[1] & 0x3Fu);
        return 2;
    }
    if (c >= 0xF0 && c < 0xF5)
    {
        if (left < 4 || (s[1] & 0xC0) != 0x80
            || (s[2] & 0xC0) != 0x80 || (s[3] & 0xC0) != 0x80)
        {
            return 0;
        }
        code = ((c & 0x07) << 18) | ((s[1] & 0x3Fu) << 12)
            | ((s[2] & 0x3Fu) << 6) | (s[3] & 0x3Fu);
        return (code < 0x10000 || code > 0x10FFFF) ? 0 : 4;
    }
    return 0;
}

// encode a valid code point, return its bytes: 1 ~ 4.
inline uint32_t utf8_encode(uint32_t code, char* out)
{
    if (code < 0x80)
    {
        out[0] = static_cast<char>(code);
        return 1;
    }
    if (code < 0x800)
    {
        out[0] = static_cast<char>(0xC0 | (code >> 6));
        out[1] = static_cast<char>(0x80 | (code & 0x3F));
        return 2;
    }
    if (code < 0x10000)
    {
        out[0] = static_cast<char>(0xE0 | (code >> 12));
        out[1] = static_cast<char>(0x80 | ((code >> 6) & 0x3F));
        out[2] = static_cast<char>(0x80 | (code & 0x3F));
        return 3;
    }
    out[0] = static_cast<char>(0xF0 | (code >> 18));
    out[1] = static_cast<char>(0x80 | ((code >> 12) & 0x3F));
    out[2] = static_cast<char>(0x80 | ((code >> 6) & 0x3F));
    out[3] = static_cast<char>(0x80 | (code & 0x3F));
    return 4;
}

// value of a hex digit, 16 if it isn't.
inline uint32_t hex_digit(char c)
{
    const uint32_t d = eco::cast_detail::tables<>::to_int(c);
    return d < 16 ? d : 16;
}


////////////////////////////////////////////////////////////////////////////////
// the text that is copied into the arena.
struct source
{
    char* begin = nullptr;
    char* end   = nullptr;      // *end == '\0'
};

// Fill line and column. "pos" is an offset of the source if "copied" is true,
// where "\r\n" is one char, or else it is an offset of the text.
inline eco::parse_result make_error(const char* message,
    const char* text, size_t size, size_t bom, size_t pos, bool copied)
{
    eco::parse_result r;
    r.message = message;
    r.line = 1;
    r.column = 1;
    size_t i = bom;
    size_t n = copied ? 0 : bom;
    while (i < size && n < pos)
    {
        const char c = text[i++];
        ++n;
        if (c == '\n' || c == '\r')
        {
            if (c == '\r' && i < size && text[i] == '\n')
            {
                ++i;
                if (!copied) { ++n; }
            }
            ++r.line;
            r.column = 1;
        }
        else if ((static_cast<uint8_t>(c) & 0xC0) != 0x80)
        {
            ++r.column;
        }
    }
    r.offset = static_cast<uint32_t>(i);
    return r;
}

// Copy the text into the arena: check utf-8 and control chars, replace "\r\n"
// and "\r" with "\n". "bom" is the size of the utf-8 bom.
inline eco::parse_result copy_source(
    const char* text, size_t size, size_t& bom, arena& mem, source& src)
{
    bom = 0;
    eco::parse_result r;
    if (size > 0xFFFFFF00u)
    {
        r.message = "text is too large";
        return r;
    }
    if (size >= 2 && (memcmp(text, "\xFF\xFE", 2) == 0
        || memcmp(text, "\xFE\xFF", 2) == 0))
    {
        return make_error("utf-16 is not supported, use utf-8",
            text, size, 0, 0, false);
    }
    if (size >= 3 && memcmp(text, "\xEF\xBB\xBF", 3) == 0) { bom = 3; }

    // nodes are usually as large as the text.
    mem.reserve(size * 2 + padding + 1024);
    char* d = mem.alloc(size + padding);
    src.begin = d;
    const char* p = text + bom;
    const char* const e = text + size;
    while (p < e)
    {
#ifdef eco_markup_sse2
        // 16 plain chars at a time. The bytes behind the text in the arena are
        // the padding, it is ok to overwrite them.
        while (e - p >= 16)
        {
            const __m128i x =
                _mm_loadu_si128(reinterpret_cast<const __m128i*>(p));
            _mm_storeu_si128(reinterpret_cast<__m128i*>(d), x);
            const __m128i control = _mm_cmpeq_epi8(
                _mm_min_epu8(x, _mm_set1_epi8(0x1F)), x);
            const __m128i space = _mm_or_si128(
                _mm_cmpeq_epi8(x, _mm_set1_epi8('\n')),
                _mm_cmpeq_epi8(x, _mm_set1_epi8('\t')));
            const uint32_t bits = static_cast<uint32_t>(_mm_movemask_epi8(
                _mm_or_si128(x, _mm_andnot_si128(space, control))));
            if (bits != 0)
            {
                const uint32_t n = lowest_bit(bits);
                p += n;
                d += n;
                break;
            }
            p += 16;
            d += 16;
        }
        if (p == e) { break; }
#endif
        const uint8_t c = static_cast<uint8_t>(*p);
        if (c >= 0x80)
        {
            // characters of a language are usually next to each other, most
            // of the cjk characters are 3 bytes.
            while (e - p >= 4)
            {
                const uint32_t x = eco::cast_detail::load_4(p);
                const uint32_t code = ((x & 0x0F) << 12)
                    | ((x >> 2) & 0x0FC0) | ((x >> 16) & 0x3F);
                if ((x & 0x00C0C0F0) != 0x008080E0 || code < 0x800
                    || code - 0xD800 < 0x800 || code >= 0xFFFE)
                {
                    break;
                }
                memcpy(d, p, 4);
                d += 3;
                p += 3;
            }
            // the other characters, and the errors.
            while (p < e && static_cast<uint8_t>(*p) >= 0x80)
            {
                uint32_t code = 0;
                const uint32_t n = utf8_decode(p, e, code);
                if (n == 0 || (code & 0xFFFFFFFEu) == 0xFFFE)
                {
                    return make_error(n == 0 ? "invalid utf-8"
                        : "invalid character", text, size, bom,
                        static_cast<size_t>(p - text), false);
                }
                for (uint32_t i = 0; i < n; ++i) { *d++ = *p++; }
            }
        }
        else if (c >= 0x20 || c == '\n' || c == '\t')
        {
            *d++ = *p++;
        }
        else if (c == '\r')
        {
            *d++ = '\n';
            p += (e - p > 1 && p[1] == '\n') ? 2 : 1;
        }
        else
        {
            return make_error("invalid control character", text, size, bom,
                static_cast<size_t>(p - text), false);
        }
    }
    src.end = d;
    memset(d, 0, static_cast<size_t>(src.begin + size + padding - d));
    return r;
}


////////////////////////////////////////////////////////////////////////////////
// read a whole file, return false if it can't be read.
inline bool read_file(const char* path, std::string& data)
{
    FILE* file = fopen(path, "rb");
    if (file == nullptr) { return false; }
    char buff[16 * 1024];
    size_t n = 0;
    data.clear();
    while ((n = fread(buff, 1, sizeof(buff), file)) > 0)
    {
        data.append(buff, n);
    }
    const bool ok = (ferror(file) == 0);
    fclose(file);
    return ok;
}


////////////////////////////////////////////////////////////////////////////////
// Check that the names are unique: compare them in pairs if there are a few
// names, or else sort them, so that a large map isn't O(n^2).
struct name_ref
{
    const char* data;
    uint32_t    size;
    uint32_t    pos;

    inline bool same(const name_ref& v) const
    {
        return size == v.size && memcmp(data, v.data, size) == 0;
    }
    inline bool operator<(const name_ref& v) const
    {
        if (size != v.size) { return size < v.size; }
        const int c = memcmp(data, v.data, size);
        return c != 0 ? c < 0 : pos < v.pos;
    }
};

// return the repeated name, null if there isn't.
inline const name_ref* find_repeated(name_ref* names, size_t count)
{
    if (count <= 16)
    {
        for (size_t i = 1; i < count; ++i)
        {
            for (size_t j = 0; j < i; ++j)
            {
                if (names[i].same(names[j])) { return &names[i]; }
            }
        }
        return nullptr;
    }
    std::sort(names, names + count);
    for (size_t i = 1; i < count; ++i)
    {
        if (names[i].same(names[i - 1])) { return &names[i]; }
    }
    return nullptr;
}
////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(markup_detail);


////////////////////////////////////////////////////////////////////////////////
// Cast the whole text to a value, return false if the text isn't a value of
// the type, or it is out of range. "out" is only changed if success.
//
// bool   : true/false, yes/no, on/off, 1/0, ignore case.
// integer: decimal, "0x1F" is hex, "0o17" is octal. "017" is decimal 17.
// float  : see string_to_double, and ".inf", "-.inf", ".nan" of yml.
template<typename type_t>
inline bool text_to(const eco::string_view& v, type_t& out)
{
    using namespace eco::markup_detail;
    const char* s = v.c_str();
    const uint32_t n = v.size();
    if constexpr (std::is_same<type_t, bool>::value)
    {
        if (iequal(s, n, "true") || iequal(s, n, "yes")
            || iequal(s, n, "on") || iequal(s, n, "1"))
        {
            out = true;
            return true;
        }
        if (iequal(s, n, "false") || iequal(s, n, "no")
            || iequal(s, n, "off") || iequal(s, n, "0"))
        {
            out = false;
            return true;
        }
        return false;
    }
    else if constexpr (std::is_integral<type_t>::value)
    {
        typedef typename std::conditional<std::is_signed<type_t>::value,
            int64_t, uint64_t>::type wide_t;
        int base = 10;
        uint32_t skip = 0;
        if (n > 2 && s[0] == '0' && (s[1] == 'x' || s[1] == 'o'))
        {
            base = (s[1] == 'x') ? 16 : 8;
            skip = 2;
            // a sign can't be behind the prefix.
            if (hex_digit(s[2]) == 16) { return false; }
        }
        eco::string_to_integer<wide_t> r(
            eco::string_view(s + skip, n - skip), base);
        if (r.error != 0
            || r.value > static_cast<wide_t>(std::numeric_limits<type_t>::max())
            || r.value < static_cast<wide_t>(std::numeric_limits<type_t>::min()))
        {
            return false;
        }
        out = static_cast<type_t>(r.value);
        return true;
    }
    else if constexpr (std::is_floating_point<type_t>::value)
    {
        static_assert(sizeof(type_t) <= sizeof(double), "use float or double");
        const uint32_t sign = (n > 0 && (s[0] == '-' || s[0] == '+')) ? 1 : 0;
        if (iequal(s + sign, n - sign, ".inf"))
        {
            const type_t inf = std::numeric_limits<type_t>::infinity();
            out = (s[0] == '-') ? -inf : inf;
            return true;
        }
        if (iequal(s, n, ".nan"))
        {
            out = std::numeric_limits<type_t>::quiet_NaN();
            return true;
        }
        eco::string_to_double<type_t> r(v);
        if (r.error != 0) { return false; }
        out = r.value;
        return true;
    }
    else if constexpr (std::is_same<type_t, std::string>::value)
    {
        out.assign(s, n);
        return true;
    }
    else
    {
        static_assert(std::is_same<type_t, eco::string_view>::value,
            "use bool, integer, float, std::string or eco::string_view");
        out = v;
        return true;
    }
}


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco);
