#pragma once
/*******************************************************************************
@ name

@ function

@ exception

@ note

--------------------------------------------------------------------------------
@ [2024-09-04] ujoy created


--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/string.hpp>
#include <eco/string/string_input.hpp>
#include <eco/export/api.hpp>
#include <eco/log.hpp>
#include <stdarg.h>
#include <thread>


eco_namespace(eco);
////////////////////////////////////////////////////////////////////////////////
struct except_data
{
    // except id
    int id = 0;                 // except id: "kind(8bit) + id(24bit)".

    // except for user
    // exp: "zhouyu;3.45;2300;"
    eco::string_input args;     // except context arguments, used by caller.

    // except for logs
    eco::log::message logs;
    
    inline except_data() {}

    inline except_data(int id, int le, int li, const char* fi, const char* fc)
        : id(id), logs(le, li, fi, fc)
    {}
};

class eco_api this_except
{
private:
    friend class except;
    static eco::except_data& data();
};


////////////////////////////////////////////////////////////////////////////////
class except : public eco::stream_t<except>
{
protected:
    eco::except_data* m_data = 0;
    inline except& rthis() { return *this; }

public:
    inline except()
    {
        m_data = &this_except::data();
    }

    inline except(
        int id, int level, int line, const char* file, const char* func)
    {
        m_data->id = id;
        logs().reset(level, line, file, func);
    }

    inline ~except()
    {
        eco::log::output(*m_data);
    }

    inline eco::log::message& logs()
    {
        return m_data->logs;
    }
    inline const eco::log::message& logs() const
    {
        return m_data->logs;
    }

    inline operator bool() const
    {
        return m_data->id != 0;
    }

    inline int id() const
    {
        return m_data->id;
    }

    template<typename args_t>
    inline except& args(args_t v)
    {
        m_data->args << v;
        m_data->args << ';';
        return rthis();
    }

    inline const char* args() const
    {
        return m_data->args.c_str();
    }

    inline except& mode(int v)
    {
        logs().mode(v);
        return rthis();
    }

    inline except& user(const char* v)
    {
        logs().user = v;
        return rthis();
    }

    inline except& aspect(const char* v)
    {
        logs().aspect = v;
        return rthis();
    }

    inline const char* what() const
    {
        return logs().info.c_str();
    }

    inline except& append(char c, uint32_t size)
    {
        logs().info.append(c, size);
        return rthis();
    }

    inline except& append(const char* str, uint32_t size)
    {
        logs().info.append(str, size);
        return rthis();
    }

    inline except& format(const char* format, ...)
    {
        return rthis();
    }
};


////////////////////////////////////////////////////////////////////////////////
// eco exception that can return <type_t> value.
template<typename type_t>
class except_r
{
public:
    inline explicit except_r(type_t value) : m_return(std::move(value))
    {}

    inline type_t operator=(const except&) &&
    {
        return std::move(m_return);
    }

private:
    type_t m_return;
};


////////////////////////////////////////////////////////////////////////////////
// return except mode: set except information in sub function
#define eco_except_1(id) \
eco::except(id, eco::log::error, __LINE__, __FILE__, __func__)
#define eco_except_2(id, level) \
eco::except(id, eco::log::level, __LINE__, __FILE__, __func__)
// return except mode: return "false" when condition is true.
#define eco_except_3(id, level, when) \
for (int w = 1; w && (when); w = 0) \
    return eco::except(id, eco::log::level, __LINE__, __FILE__, __func__)
// return except mode: return "value" when condition is true.
// "=" binds looser than "." and "<<", so chained calls apply to the except
// first, then except_r turns the whole expression into "value".
#define eco_except_4(id, level, when, value) \
for (int w = 1; w && (when); w = 0) \
    return eco::except_r(value) = \
    eco::except(id, eco::log::level, __LINE__, __FILE__, __func__)
// return except mode:
#define eco_except(...) eco_macro_overload(eco_except_,__VA_ARGS__)

// throw except mode: throw except reading from config.
#define eco_throw_1(id) \
throw eco::except(id, eco::log::error, __LINE__, __FILE__, __func__)
#define eco_throw_2(id, level) \
throw eco::except(id, eco::log::level, __LINE__, __FILE__, __func__)
// throw except mode: throw except when condition is true.
#define eco_throw_3(id, level, when) \
for (int w = 1; w && (when); w = 0)  \
    throw eco::except(id, eco::log::level, __LINE__, __FILE__, __func__)
// throw except mode:
#define eco_throw(...) eco_macro_overload(eco_throw_,__VA_ARGS__)


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco);