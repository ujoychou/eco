#pragma once
/*******************************************************************************
@ name
runtime type.

@ function
1. runtime type. exp: mfc runtime create.


@ exception

@ note

--------------------------------------------------------------------------------
@ [history ver 1.0]
@ ujoy modifyed on 2021-11-20


--------------------------------------------------------------------------------
* copyright(c) 2016 - 2025, ujoy, reserved all right.

*******************************************************************************/
#include <eco/export/api.hpp>
#include <eco/string/string_c.hpp>


eco_namespace(eco);
eco_namespace(rtt);
class type;
////////////////////////////////////////////////////////////////////////////////
class object
{
	eco_object(object);
public:
	typedef eco::rtt::object::ptr (*create_t)(void);

	inline object() {}
	virtual ~object(void) {}

	// get class info of this object.
	virtual const eco::rtt::type* get_type() const = 0;

	// get the class info of this object.
	inline static const eco::rtt::type* type()
	{
		return nullptr;
	}

	inline static const char* type_name()
	{
		return eco_macro_str_(object);
	}

	template<typename object_t>
	inline static object::ptr cast(eco::rtt::object::ptr& obj)
	{
		return std::dynamic_pointer_cast<object_t>(obj);
	}

	// check is the kind of class.
	inline bool kind_of(const object& obj) const;
	template<typename object_t> inline bool kind_of() const;

	// check is the same class.
	inline bool same_of(const char* name) const;
	template<typename object_t> inline bool same_of() const;
};


////////////////////////////////////////////////////////////////////////////////
class eco_api type_registry
{
public:
	static void set_type(const char* name, const eco::rtt::type* type);
	static const eco::rtt::type* get_type(const char* name);
	static eco::rtt::object::ptr create(const char* name);
};


////////////////////////////////////////////////////////////////////////////////
class type
{
	eco_noncopyable(type);
public:
	// init.
	inline type(
		const char* name,
		const type* parent,
		eco::rtt::object::create_t create)
		: m_name(name), m_parent(parent), m_create(create)
	{
		rtt::type_registry::set_type(name, this);
	}

	// get type name of this type.
	inline const char* name() const { return m_name; }

	// get parent of this type.
	inline const eco::rtt::type* parent() const { return m_parent; }

	// is kind of runtime class.
	inline bool kind_of(const eco::rtt::type* type) const
	{
		const eco::rtt::type* sup = this;
		for (; sup != nullptr && type != sup; sup = sup->m_parent) {}
		return (sup != nullptr);
	}

	// create rtobject.
	inline eco::rtt::object::ptr create() const
	{
		return m_create();
	}
	static inline eco::rtt::object::ptr create(const char* name)
	{
		return rtt::type_registry::create(name);
	}
	template<typename object_t>
	static inline typename object_t::ptr create()
	{
		return std::dynamic_pointer_cast<object_t>(
			create(object_t::type_name()));
	}
	template<typename object_t>
	static inline typename object_t::ptr create(const char* name)
	{
		return std::dynamic_pointer_cast<object_t>(create(name));
	}

private:
	const char* m_name;
	const eco::rtt::type* m_parent;
	eco::rtt::object::create_t m_create;
};


////////////////////////////////////////////////////////////////////////////////
inline bool eco::rtt::object::kind_of(const eco::rtt::object& obj) const
{
	return get_type()->kind_of(obj.get_type());
}
template<typename object_t>
inline bool eco::rtt::object::kind_of() const
{
	return get_type()->kind_of(object_t::type());
}
inline bool eco::rtt::object::same_of(const char* name) const
{
	return eco::equal(get_type()->name(), name);
}
template<typename object_t>
inline bool eco::rtt::object::same_of() const
{
	return get_type() == object_t::type();
}


////////////////////////////////////////////////////////////////////////////////
// type init when compile time: rtt
template<typename object_t, typename parent_t>
struct type_init { static eco::rtt::type type; };
template<typename object_t, typename parent_t>
eco::rtt::type type_init<object_t, parent_t>::type(
	object_t::type_name(), parent_t::type(), &object_t::create);

// type init when compile time: rtt_interface
template<typename object_t>
struct type_init_null { static eco::rtt::type type; };
template<typename object_t>
eco::rtt::type type_init_null<object_t>::type(
	object_t::type_name(), eco::rtt::object::type(), 0);


////////////////////////////////////////////////////////////////////////////////
// runtime object implement.
#define eco_rtt__(object_t, name)\
public:\
	typedef std::weak_ptr<object_t> wptr;\
	typedef std::shared_ptr<object_t> ptr;\
	virtual const eco::rtt::type* get_type() const { return type(); }\
	inline static const char* type_name() { return name; }
	
// runtime object who is a instance can be created.
#define eco_rtt_2(object_t, parent_t)\
eco_rtt_3(object_t, parent_t, eco_macro_str(object_t))
#define eco_rtt_3(object_t, parent_t, name)\
eco_rtt__(object_t, name)\
inline static const eco::rtt::type* type()\
{\
	return &eco::rtt::type_init<object_t, parent_t>::type;\
}\
inline static eco::rtt::object::ptr create()\
{\
	return std::allocate_shared<object_t>(std::allocator<object_t>());\
}
#define eco_rtt(...) eco_macro_overload(eco_rtt_,__VA_ARGS__)

// runtime object who is a interface cann't be created.
#define eco_rtti_1(object_t)\
eco_rtti_2(object_t, eco_macro_str(object_t))
#define eco_rtti_2(object_t, name) \
eco_rtt__(object_t, name)\
inline static const eco::rtt::type* type()\
{\
	return &eco::rtt::type_init_null<object_t>::type;\
}\
inline static typename object_t::ptr create(const char* n)\
{\
	return std::dynamic_pointer_cast<object_t>(\
		eco::rtt::type_registry::create(n));\
}
#define eco_rtti(...) eco_macro_overload(eco_rtti_,__VA_ARGS__)


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(rtt);
eco_namespace_end(eco);