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
#include <eco/rtt.hpp>
#include <iostream>


eco_namespace(eco);
eco_namespace(log);
////////////////////////////////////////////////////////////////////////////////
class sink_console : public eco::log::sink
{
    eco_rtt(sink_console, eco::log::sink, "file");
public:
    void post(eco::string_input& msg) override
    {
        std::cout << msg.c_str() << std::endl;
    }
};


////////////////////////////////////////////////////////////////////////////////
class sink_file : public eco::log::sink
{
    eco_rtt(sink_file, eco::log::sink, "console");
public:
    void post(eco::string_input& msg) override
    {
        // call eco::os::write_file();
        // call eco::os::write_mmap(), when high throughput.
        fwrite(msg.data(), msg.size(), 1, m_file);
        fflush(m_file);
    }

private:
    FILE* m_file = 0;
    char* m_path = 0;
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(log);
eco_namespace_end(eco);