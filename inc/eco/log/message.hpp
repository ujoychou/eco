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
#include <eco/string.hpp>
#include <eco/string/string_input.hpp>
#include <eco/thread.hpp>
#include <eco/datetime.hpp>
#include <eco/log/chain.hpp>


eco_namespace(eco);
eco_namespace(log);
////////////////////////////////////////////////////////////////////////////////
enum
{
    none    = 0,

    // for developer
    debug	= 1,
    trace	= 2,

    // for user
    info	= 6,
    key	    = 7,
    warn	= 8,

    // for error
    error	= 11,
    bug  	= 12,       // program bugs
    sys     = 13,       // system error
    hard    = 14,       // hardware error

    // for fatal
    fatal	= 31,
};
typedef uint8_t level;

// modula id: [1, 255], modula name config in <logger>.
typedef uint8_t  modula;
const modula modula_all = 0;
const modula modula_max = 255;

// communication mode
enum
{
    msg     = 0,        // :: message
	req     = 1,        // -- request
	rsp     = 2,        // == response
	pub     = 3,        // << publish
	sub     = 4,        // >> subscribe
};
typedef uint8_t mode;

// int level (4byte) = level (1byte) + modula (1byte) + mode (1byte)
inline int level_level(int v)
{
    return v & 0x000000FF;
}
inline int level_modula(int v)
{
    return v & 0x0000FF00;
}
inline int level_mode(int v)
{
    return v & 0x00FF0000;
}
inline int level_level(int level, int value)
{
    return level | value;
}
inline int level_modula(int level, int value)
{
    return level | (value << 8);
}
inline int level_mode(int level, int value)
{
    return level | (value << 16);
}


////////////////////////////////////////////////////////////////////////////////
class message
{
    // space
    int             level_ = 0;
public:
    int             line = 0;
    const char*     file = 0;
    const char*     func = 0;

    // time
    uint64_t        chain = 0;
    int64_t         time = 0;
    
    // context
    const char*     modula_cache = 0;
    const char*     aspect = 0;
    const char*     mode_cache = 0;
    const char*     user = 0;

    // message
    eco::string_input info;
    
    // space init
    inline message(int level, int line, const char* file,  const char* func)
        : level_(level), line(line), file(file), func(func), aspect(0), user(0)
    {}
    inline message() {}

    inline void reset(int l1, int l2, const char* f1,  const char* f2)
    {
        level_ = l1;
        line = l2;
        file = f1;
        func = f2;
        aspect = user = 0;
    }

    inline int mode() const
    {
        return eco::log::level_mode(level_);
    }

    inline int modula() const
    {
        return eco::log::level_modula(level_);
    }

    inline int level() const
    {
        return eco::log::level_level(level_);
    }

    inline message& mode(int v)
    {
        level_ = eco::log::level_mode(level_, v);
        return *this;
    }

    inline message& modula(int v)
    {
        level_ = eco::log::level_modula(level_, v);
        return *this;
    }

    inline message& level(int v)
    {
        level_ = eco::log::level_level(level_, v);
        return *this;
    }
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(log);
eco_namespace_end(eco);