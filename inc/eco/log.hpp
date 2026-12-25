#pragma once
/*******************************************************************************
@ name

@ function

@ exception

@ note

--------------------------------------------------------------------------------
@ [2024-08-21] ujoy created


--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/log/message.hpp>
#include <eco/log/config.hpp>
#include <eco/log/each.hpp>
#include <eco/log/logger.hpp>
#include <stdarg.h>


eco_namespace(eco);
class except_data;
eco_namespace(log);
////////////////////////////////////////////////////////////////////////////////
eco_api void append(eco::log::logger& logger);
eco_api void remove(eco::log::logger& logger);
eco_api void start(const eco::log::config& conf);
eco_api void output(eco::log::message& log);
eco_api void output(eco::except_data& except);
eco_api void modula(int modula, const char* name);
eco_api eco::bool_t level_match(int level);


////////////////////////////////////////////////////////////////////////////////
class stream
    : public eco::stream_t<eco::log::stream>
    , public eco::format_t<eco::log::stream>
{
public:
    inline stream(int level, int line, const char* file, const char* func)
        : m_message(level, line, file, func)
    {}

    inline ~stream()
    {
        eco::log::output(m_message);
    }

    inline eco::string_input& input()
    {
        return m_message.info;
    }

    inline stream& append(char c, uint32_t size)
    {
        input().append(c, size);
        return *this;
    }

    inline stream& append(const char* str, uint32_t size)
    {
        input().append(str, size);
        return *this;
    }

    inline stream& aspect(const char* v)
    {
        m_message.aspect = v;
        return *this;
    }

    inline stream& mode(int v)
    {
        m_message.mode(v);
        return *this;
    }

    inline stream& user(const char* v)
    {
        m_message.user = v;
        return *this;
    }

    inline stream& format(const char* format, ...)
    {
        return *this;
    }

    inline stream& printf(const char* format, ...)
    {
        return *this;
    }

private:

    eco::log::message m_message;
};


////////////////////////////////////////////////////////////////////////////////
struct modula_register
{
    inline modula_register(int modula, const char* name)
    {
        eco::log::modula(modula, name);
    }
};

template<int modula, const char* name>
struct modula_init
{
    static modula_register reg;
    inline static int l(int level) { return level; }
};
template<int modula, const char* name>
eco::log::modula_register modula_init<modula, name>::reg(modula, name);
////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(log);
eco_namespace_end(eco);


////////////////////////////////////////////////////////////////////////////////
// eco_log_level
#define eco_log_level_1(level) \
for (int w = eco::log::level_match(level); w; w = 0) \
    eco::log::stream(level, __LINE__, __FILE__, __func__)
#define eco_log_level_2(level, when) \
for (int w = (when) && eco::log::level_match(level); w; w = 0) \
    eco::log::stream(level, __LINE__, __FILE__, __func__)
#define eco_log_level_3(level, each_count, each_duration) \
for (int w = eco::log::level_match(level); w; w = 0) \
    for (static const eco::log::each<each_count, each_duration> each; \
         w && const_cast<eco::log::each<each_count, each_duration>&>(each).is(); \
         w = 0) \
        eco::log::stream(level, __LINE__, __FILE__, __func__)
#define eco_log_level_4(level, when, each_count, each_duration) \
for (int w = (when) && eco::log::level_match(level); w; w = 0) \
    for (static const eco::log::each<each_count, each_duration> each; \
         w && const_cast<eco::log::each<each_count, each_duration>&>(each).is(); \
         w = 0) \
        eco::log::stream(level, __LINE__, __FILE__, __func__)
#define eco_log_level(...) eco_macro_overload(eco_log_level_,__VA_ARGS__)

// eco_log
#define eco_log_1(level) \
eco_log_level_1(eco::log::level)
#define eco_log_2(level, when) \
eco_log_level_2(eco::log::level, when)
#define eco_log_3(level, each_count, each_duration) \
eco_log_level_3(eco::log::level, each_count, each_duration)
#define eco_log_4(level, when, each_count, each_duration) \
eco_log_level_4(eco::log::level, when, each_count, each_duration)
#define eco_log(...) eco_macro_overload(eco_log_,__VA_ARGS__)

// eco_log_modula
#define eco_log_modula(modula, level, ...) \
eco_log_level(eco::log::level_modula(eco::log::level, modula), ##__VA_ARGS__)
// exp: modula_log, modula name config in eco.xml
// #define modula1_log(l, ...) eco_log_modula(1, l, ##__VA_ARGS__)
// #define modula2_log(l, ...) eco_log_modula(2, l, ##__VA_ARGS__)
// exp: aspect_log
// #define aspect1_log(l, ...) eco_log(l, ##__VA_ARGS__).aspect("aspect1")
// #define aspect2_log(l, ...) eco_log(l, ##__VA_ARGS__).aspect("aspect2")