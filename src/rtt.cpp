#include <eco/rtt.hpp>
////////////////////////////////////////////////////////////////////////////////
#include <map>
#include <string>


eco_namespace(eco);
eco_namespace(rtt);
////////////////////////////////////////////////////////////////////////////////
struct type_registry_impl
{
	std::map<std::string, const eco::rtt::type*> map;
};
static type_registry_impl& get_impl()
{
    static type_registry_impl impl;
    return impl;
}


////////////////////////////////////////////////////////////////////////////////
void type_registry::set_type(const char* name, const eco::rtt::type* type)
{
    get_impl().map[name] = type;
} 
const eco::rtt::type* type_registry::get_type(const char* name)
{
    auto& impl = get_impl();
    auto it = impl.map.find(name);
    return (it != impl.map.end()) ? it->second : nullptr;
}
eco::rtt::object::ptr type_registry::create(const char* name)
{
    const eco::rtt::type* type = get_type(name);
    return (type != nullptr) ? type->create() : eco::rtt::object::ptr();
}


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(rtt);
eco_namespace_end(eco);