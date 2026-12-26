#pragma once
/*******************************************************************************
@ name
    string_input.hpp

@ function
    eco::string_input: append text to a buffer of the caller, it is also the
    output of eco::vformat and eco::vprintf.

@ note
    1. The buffer isn't owned, it must live longer than the string_input.
    2. The text always ends with '\0', if there is a buffer.
    3. If the buffer is full: the text is truncated, a utf-8 char is never cut
       in half, and everything behind it is dropped, until clear() or reset().
       A derived class can set "m_grow" to grow or to flush the buffer.

--------------------------------------------------------------------------------
@ [2024-08-24] ujoy created
@ [2026-12-26] ujoy rewrite: size and capacity are separated, format & printf.

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/string/stream.hpp>
#include <eco/format/arg.hpp>


eco_namespace(eco)
////////////////////////////////////////////////////////////////////////////////
class string_input : public eco::stream_t<string_input>
{
    eco_noncopyable(string_input);
public:
    inline string_input() {}

    // "size" is the size of the buffer, it includes the '\0'.
    inline string_input(char* buff, uint32_t size)
    {
        reset(buff, size);
    }

    inline void reset(char* buff, uint32_t size)
    {
        m_buff = (size > 0) ? buff : nullptr;
        m_capacity = (m_buff != nullptr) ? size - 1 : 0;
        clear();
    }

    inline void clear()
    {
        m_size = 0;
        m_limit = m_capacity;
        m_truncated = false;
        if (m_buff != nullptr) { m_buff[0] = '\0'; }
    }

public:
    inline string_input& append(const char* str, uint32_t size)
    {
        if (size == 0) { return *this; }
        if (eco_unlikely(size > left())) { return append_full(str, size); }
        copy(&m_buff[m_size], str, size);
        return commit(size);
    }

    // append "size" chars of c.
    inline string_input& append(char c, uint32_t size)
    {
        if (size == 0) { return *this; }
        if (eco_unlikely(size > left())) { return append_full(c, size); }
        memset(&m_buff[m_size], c, size);
        return commit(size);
    }

    // Append "size" chars that are written by the caller to the returned address.
    // return null if there isn't enough room: nothing is appended.
    inline char* extend(uint32_t size)
    {
        if (eco_unlikely(size > left())) { return nullptr; }
        char* const text = &m_buff[m_size];
        commit(size);
        return text;
    }

    // append the text of "{}" style, see eco::vformat.
    template<typename... args_t>
    inline string_input& format(
        const eco::string_view& format, const args_t&... args)
    {
        const eco::format_arg list[sizeof...(args_t) + 1] = {
            eco::format_arg(args)... };
        eco::vformat(*this, format,
            eco::format_args(list, static_cast<uint32_t>(sizeof...(args_t))));
        return *this;
    }

    // append the text of "%d" style, see eco::vprintf.
    template<typename... args_t>
    inline string_input& printf(
        const eco::string_view& format, const args_t&... args)
    {
        const eco::format_arg list[sizeof...(args_t) + 1] = {
            eco::format_arg(args)... };
        eco::vprintf(*this, format,
            eco::format_args(list, static_cast<uint32_t>(sizeof...(args_t))));
        return *this;
    }

public:
    inline const char* c_str() const { return m_buff ? m_buff : ""; }
    inline const char* data() const  { return c_str(); }
    inline uint32_t size() const     { return m_size; }
    inline bool empty() const        { return m_size == 0; }
    // the max size of the text, without '\0'.
    inline uint32_t capacity() const { return m_capacity; }
    // how many chars can be appended, it is 0 if the text is truncated.
    inline uint32_t left() const     { return m_limit - m_size; }
    // some text is dropped because the buffer is full.
    inline bool truncated() const    { return m_truncated; }

protected:
    // Make room for "size" more chars: grow the buffer or flush it. Less room
    // is fine, then it is called again; no room at all: the text is truncated.
    typedef void (*grow_t)(string_input& input, uint32_t size);

    inline string_input& commit(uint32_t size)
    {
        m_size += size;
        m_buff[m_size] = '\0';
        return *this;
    }

private:
    // most of the texts are short: two blocks that overlap are cheaper than a
    // call of memcpy. size > 0.
    static inline void copy(char* to, const char* from, uint32_t size)
    {
        if (size > 16) { memcpy(to, from, size); }
        else if (size >= 8) { copy_2<uint64_t>(to, from, size); }
        else if (size >= 4) { copy_2<uint32_t>(to, from, size); }
        else
        {
            const char mid = from[size / 2];
            const char last = from[size - 1];
            to[0] = from[0];
            to[size / 2] = mid;
            to[size - 1] = last;
        }
    }
    template<typename block_t>
    static inline void copy_2(char* to, const char* from, uint32_t size)
    {
        block_t first;
        block_t last;
        memcpy(&first, from, sizeof(block_t));
        memcpy(&last, from + size - sizeof(block_t), sizeof(block_t));
        memcpy(to, &first, sizeof(block_t));
        memcpy(to + size - sizeof(block_t), &last, sizeof(block_t));
    }

    // return false if there is no room any more.
    inline bool grow(uint32_t size)
    {
        if (m_grow == nullptr || m_truncated) { return false; }
        m_grow(*this, size);
        return left() > 0;
    }

    inline void truncate()
    {
        m_limit = m_size;
        m_truncated = true;
    }

    eco_inline_never string_input& append_full(const char* str, uint32_t size)
    {
        while (grow(size))
        {
            const uint32_t n = (size < left()) ? size : left();
            memcpy(&m_buff[m_size], str, n);
            commit(n);
            str += n;
            size -= n;
            if (size == 0) { return *this; }
        }
        const uint32_t n = utf8_fit(str, left());
        if (n > 0)
        {
            memcpy(&m_buff[m_size], str, n);
            commit(n);
        }
        truncate();
        return *this;
    }

    eco_inline_never string_input& append_full(char c, uint32_t size)
    {
        while (grow(size))
        {
            const uint32_t n = (size < left()) ? size : left();
            memset(&m_buff[m_size], c, n);
            commit(n);
            size -= n;
            if (size == 0) { return *this; }
        }
        const uint32_t n = left();
        if (n > 0)
        {
            memset(&m_buff[m_size], c, n);
            commit(n);
        }
        truncate();
        return *this;
    }

    // str is cut behind n chars: move back to the begin of the utf-8 char, it
    // has 3 following bytes (10xxxxxx) at most.
    static inline uint32_t utf8_fit(const char* str, uint32_t n)
    {
        for (uint32_t i = 0; i <= 3 && i <= n; ++i)
        {
            if ((str[n - i] & 0xC0) != 0x80) { return n - i; }
        }
        return n;       // it isn't utf-8
    }

protected:
    char*       m_buff = nullptr;
    uint32_t    m_size = 0;
    uint32_t    m_capacity = 0;     // without '\0'
    uint32_t    m_limit = 0;        // m_capacity, or m_size if truncated
    bool        m_truncated = false;
    grow_t      m_grow = nullptr;
};


////////////////////////////////////////////////////////////////////////////////
// Format to any object with append(const char*, size), exp: std::string.
//
// The text is written to a small buffer on the stack, and it is flushed to the
// object if the buffer is full.
template<typename output_t>
class format_output : public eco::string_input
{
public:
    explicit inline format_output(output_t& output) : m_output(output)
    {
        reset(m_text, sizeof(m_text));
        m_grow = &format_output::on_grow;
    }

    // it must be called at last. It isn't done by the destructor, because
    // append() may throw.
    inline void flush()
    {
        if (size() > 0) { m_output.append(data(), size()); }
        clear();
    }

private:
    static void on_grow(eco::string_input& input, uint32_t)
    {
        static_cast<format_output&>(input).flush();
    }

    output_t& m_output;
    char      m_text[256];
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco)


////////////////////////////////////////////////////////////////////////////////
// the engine of format() and printf(), it needs the classes above.
#include <eco/format/vformat.inl>
#include <eco/format/vprintf.inl>
