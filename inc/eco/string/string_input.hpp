#pragma once
/*******************************************************************************
@ name

@ function

@ exception

@ note

--------------------------------------------------------------------------------
@ [2024-08-24] ujoy created


--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <eco/string/stream.hpp>
#include <eco/string/format.hpp>


eco_namespace(eco)
////////////////////////////////////////////////////////////////////////////////
class string_input : 
	public eco::stream_t<string_input>,
	public eco::format_t<string_input>
{
public:
	inline string_input()
	{}

	inline string_input(char* buff, uint32_t size)
		: m_buff(buff), m_size(size)
	{}

	inline void reset(char* buff, uint32_t size)
    {
		m_buff = buff;
		m_size = size;        
    }

    inline uint32_t left() const
    {
        return m_size - m_curr;
    }

    inline uint32_t size_no_overflow(uint32_t size) const
    {
        uint32_t size_left = left();
        return (size_left < size ? size_left : size);
    }

	inline string_input& append(char c, uint32_t size)
	{
		size = size_no_overflow(size);
		if (size == 0) { return *this; }
		if (size == 1) { return append(c); }
		memset(&data()[m_size], c, size);
		m_size += size;
		return *this;
	}

	inline string_input& append(const char* str, uint32_t size)
	{
		size = size_no_overflow(size);
		if (size == 0) { return *this; }
		memcpy(&data()[m_size], str, size);
		m_size += size;
		return *this;
	}

	inline const char* c_str() const
	{
		return m_buff;
	}

	inline const void* data() const
	{
		return m_buff;
	}

	inline uint32_t size() const
	{
		return m_size;
	}

private:
	inline string_input& append(char c)
	{
		data()[m_curr++] = c;
		return *this;
	}

	inline char* data()
	{
		return m_buff;
	}

	char*		m_buff = 0;
	uint32_t 	m_size = 0;
	uint32_t 	m_curr = 0;
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco)