/*******************************************************************************
@ name

@ function

@ exception

@ note

--------------------------------------------------------------------------------
@ [2025-08-13] ujoy created


--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/log/logger.hpp>


eco_namespace(eco);
eco_namespace(log);
// time (thread) [level] (chain) <modula/aspect> mode @user {message} [pos] #err
////////////////////////////////////////////////////////////////////////////////
class logger : public eco::log::logger
{
    eco_rtt(logger, eco::log::logger, "eco_logger");
public:
    // input: its buffer is eco::cache::entry_borrow_log().
    inline void format(eco::string_input& input,
        eco::log::message& m, eco::log::config& c)
    {
        // "time (thread) [level] (chain)"
        //input << msg->time.stamp(eco::datetime::iso_m) << ' ';
        //entry << eco::group(msg->thread) << ' ';
        input << eco::square(m.level()) << ' ';
        input << eco::group(m.chain) << ' ';

        // <modula.aspect>
        const char* modula = m.modula_cache;
        const char* aspect = c.aspect()
            ? eco::find_function(m.func) : NULL;
        if (modula || aspect)
        {
            input << '<';
            if (modula) { input << modula; }
            if (modula && aspect) { input << '.'; }
            if (aspect) { input << aspect; }
            input << "> ";
        }

        // mode @user
        input << mode_name(m.mode()) << ' ';
        input << '@' << m.user << ' ';

        // {message}
        input << '{';
        input.append(m.info.c_str(), m.info.size());
        input << '}';

        // [pos] = {file:line}
        input << '[' << eco::find_filename(m.file, 1);
        input << ':' << m.line << ']';
    }

    inline void format(eco::string_input& input,
        eco::except_data& except, eco::log::config& c)
    {
        // #err
        format(input, except.logs, c);
        input << '#' << except.id;
    }

    void output(eco::log::message& msg) override
    {
        
    }

    void output(eco::except_data& msg) override
    {
        
    }


};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(log);
eco_namespace_end(eco);