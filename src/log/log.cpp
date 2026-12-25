#include <eco/log.hpp>
////////////////////////////////////////////////////////////////////////////////
#include <memory>
#include <vector>
#include <except.hpp>
#include <logger.hpp>


eco_namespace(eco);
eco_namespace(log);
////////////////////////////////////////////////////////////////////////////////
class implement
{
public:
    eco::log::config        m_config;
    eco::string_view        m_modula_name[32];
    uint16_t                m_modula_level[32] = { 1 };
    std::vector<eco::log::logger::ptr> m_loggers;

public:
    static inline const char* level_name(int l)
    {
        switch (eco::log::level_level(l))
        {
        case eco::log::info:  return "info ";
        case eco::log::warn:  return "warn ";
        case eco::log::error: return "error";
        case eco::log::debug: return "debug";
        case eco::log::trace: return "trace";
        case eco::log::fatal: return "fatal";
        default: break;
        }
        return "none ";
    }

    static inline const char* mode_name(int v)
    {
        switch (v)
        {
        case eco::log::msg: return "::";
        case eco::log::req: return "--";
        case eco::log::rsp: return "==";
        case eco::log::pub: return "<<";
        case eco::log::sub: return ">>";
        default: break;
        }
        return "";
    }

    inline eco::bool_t level_match(eco::log::level l)
    {
        int mm = eco::log::level_modula(l);
        int ll = eco::log::level_level(l);
        return mm <= modula_max && ll >= m_modula_level[mm];
    }

    inline const char* modula_name(int l)
    {
        int m = eco::log::level_modula(l);
        eco::string_view& view = m_modula_name[m];
        return view.null() ? m_modula_name[0].c_str() : view.c_str();
    }

    inline void modula(int modula, const char* name)
    {
        if (modula >= 0 && modula <= eco::log::modula_max)
        {
            m_modula_name[modula] = eco::string_view(name);
        }
    }
};
static eco::log::implement impl;


////////////////////////////////////////////////////////////////////////////////
void start(const eco::log::config& conf)
{
    // entry cache
    uint32_t size = eco::align_up(conf.entry_size(), 8);
    uint32_t count = conf.cache_size() / size;
    //eco::cache::init_logs(size, count);
    impl.m_config = conf;

    // create eco logger
    auto obj = eco::rtt::type::create<eco::log::logger>("eco_logger");
    if (obj) { impl.m_loggers.push_back(obj); }
}


// time (thread) [level] (chain) <modula.aspect> mode @user message {pos} #{err}
////////////////////////////////////////////////////////////////////////////////
void output(eco::log::message& msg)
{
    msg.modula_cache = impl.modula_name(msg.modula());
    for (auto& logger : impl.m_loggers)
    {
        logger->output(msg);
    }
}
void output(eco::except_data& except)
{
    except.logs.modula_cache = impl.modula_name(except.logs.modula());
    for (auto& logger : impl.m_loggers)
    {
        logger->output(except);
    }
}
void modula(int modula, const char* name)
{
    impl.modula(modula, name);
}
eco::bool_t level_match(eco::log::level l)
{
    return impl.level_match(l);
}


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(log);
eco_namespace_end(eco);