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
#include <eco/cast/cast_double.hpp>
#include <eco/cast/cast_integer.hpp>
#include <string>
#include <type_traits>


eco_namespace(eco);
////////////////////////////////////////////////////////////////////////////////
inline bool cast(const eco::string_view& v, eco::bool_format format)
{
	if (v.null()) { return false; }
	if (format == eco::bool_format_01)
		return v[0] == '1';
	if (format == eco::bool_format_tf)
		return iequal(v.c_str(), "true", v.size());
	if (format == eco::bool_format_yn)
		return iequal(v.c_str(), "yes", v.size());
	return false;
}

////////////////////////////////////////////////////////////////////////////////
// cast string to type
template <typename T>
inline T cast(const eco::string_view& v);

template<> inline bool cast(const eco::string_view& v)
{
	return cast(v, bool_format_01);
}
template<> inline int8_t cast(const eco::string_view& v)
{
	return static_cast<uint8_t>(eco::string_to_integer<int32_t>(v).value);
}
template<> inline uint8_t cast(const eco::string_view& v)
{
	return static_cast<uint8_t>(eco::string_to_integer<int32_t>(v).value);
}
template<> inline int16_t cast(const eco::string_view& v)
{
	return static_cast<int16_t>(eco::string_to_integer<int32_t>(v).value);
}
template<> inline uint16_t cast(const eco::string_view& v)
{
	return static_cast<uint16_t>(eco::string_to_integer<int32_t>(v).value);
}
template<> inline int32_t cast(const eco::string_view& v)
{
	return eco::string_to_integer<int32_t>(v).value;
}
template<> inline uint32_t cast(const eco::string_view& v)
{
	return eco::string_to_integer<uint32_t>(v).value;
}
template<> inline int64_t cast(const eco::string_view& v)
{
	return eco::string_to_integer<int64_t>(v).value;
}
template<> inline uint64_t cast(const eco::string_view& v)
{
	return eco::string_to_integer<uint64_t>(v).value;
}
template<> inline float cast(const eco::string_view& v)
{
	return eco::string_to_double<float>(v).value;
}
template<> inline double cast(const eco::string_view& v)
{
	return eco::string_to_double<double>(v).value;
}


////////////////////////////////////////////////////////////////////////////////
// cast type to const c_str(char*), shim class.
class c_str
{
public:
	inline operator const char*() const
	{
		return result.c_str();
	}

	inline const char* value() const
	{
		return result.c_str();
	}

	inline uint32_t size() const
	{
		return result.size();
	}

	inline c_str(int32_t v, uint8_t base = 10, uint8_t width = 0, char hold = ' ')
	{
		integer_to_string().format(base, width, hold).cast(v, result);
	}
	inline c_str(uint32_t v, uint8_t base = 10, uint8_t width = 0, char hold = ' ')
	{
		integer_to_string().format(base, width, hold).cast(v, result);
	}
	inline c_str(int64_t v, uint8_t base = 10, uint8_t width = 0, char hold = ' ')
	{
		integer_to_string().format(base, width, hold).cast(v, result);
	}
	inline c_str(uint64_t v, uint8_t base = 10, uint8_t width = 0, char hold = ' ')
	{
		integer_to_string().format(base, width, hold).cast(v, result);
	}

	template<typename float_t,
		typename std::enable_if<
			std::is_floating_point<float_t>::value, int>::type = 0>
	inline c_str(float_t v, int prec = -1,
		eco::bool_t sicentific = false, eco::bool_t percent = false)
	{
		// long double is cast to double.
		typedef typename std::conditional<
			sizeof(float_t) == 4, float, double>::type value_t;
		eco::double_to_string<value_t> conv(
			sicentific ? double_format::mode_e : double_format::mode_f,
			static_cast<int8_t>(prec < 0 ? -1 : prec < 100 ? prec : 100),
			percent != 0);
		conv.cast(static_cast<value_t>(v));
		result.push_front(conv.c_str(), conv.size());
	}
	
private:
	eco::cast_detail::result result;
};


////////////////////////////////////////////////////////////////////////////////
// cast bool to string
inline const char* cast(
	bool v, eco::bool_format format = eco::bool_format_01)
{
	if (format == eco::bool_format_01)
		return v ? "1" : "0";
	if (format == eco::bool_format_tf)
		return v ? "true" : "false";
	if (format == eco::bool_format_yn)
		return v ? "yes" : "no";
	return "bool";
}

// cast integer to string
template<typename int_t,
    typename std::enable_if<std::is_integral<int_t>::value, int>::type = 0>
inline std::string cast(int_t v, uint8_t width = 0, char hold = ' ')
{
	eco::c_str s(v, 10, width, hold);
	return std::string(s, s.size());
}

// cast float to string
template<typename float_t,
    typename std::enable_if<std::is_floating_point<float_t>::value, int>::type = 0>
inline std::string cast(float_t v, int precision = -1, bool_t percent = false)
{
	eco::c_str s(v, precision, false, percent);
	return std::string(s, s.size());
}


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco);
