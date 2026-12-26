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
#include <eco/log/config.hpp>
#include <eco/log/message.hpp>
#include <eco/rtt.hpp>
#include <eco/except.hpp>


eco_namespace(eco);
eco_namespace(log);
////////////////////////////////////////////////////////////////////////////////
class sink
{
    eco_rtti(sink);
public:
    virtual ~sink() {}
    virtual void init() = 0;
    virtual void exit() = 0;
    virtual void post(eco::string_input& msg) = 0;
};


////////////////////////////////////////////////////////////////////////////////
class logger : public eco::rtt::object
{
    eco_rtti(logger);
public:
    virtual ~logger() {}
    virtual void start(const eco::log::config& conf) = 0;
    virtual void output(eco::log::message& msg) = 0;
    virtual void output(eco::except_data& except) = 0;
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(log);
eco_namespace_end(eco);