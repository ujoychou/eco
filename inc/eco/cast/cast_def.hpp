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
#include <eco/prec.hpp>
#include <eco/string/string_c.hpp>
#include <eco/string/string_view.hpp>
#include <limits>


eco_namespace(eco);
eco_namespace(cast_detail);
////////////////////////////////////////////////////////////////////////////////
template<typename T = void>
struct tables
{
	// const arrays (not pointers): the address is a link time constant, so
	// that a lookup doesn't need to load the table pointer first.
	static const char CHAR_100[201];	// "00" "01" ... "99"
	static const char CHAR_256[513];	// "00" "01" ... "FF"
	static const char CHAR_UPPER[39];	// 36 digits + "BX" (prefix chars)
	static const char CHAR_LOWER[39];
	static const uint8_t ASCII_TO_INT[80];

	// char to int
	static inline uint8_t to_int(char c)
	{
		return (c < '0' || c > 'z') ? 36 : ASCII_TO_INT[c - '0'];
	}
};
template<typename T>
const char tables<T>::CHAR_100[201] = "00010203040506070809"
"101112131415161718192021222324252627282930313233343536373839"
"404142434445464748495051525354555657585960616263646566676869"
"707172737475767778798081828384858687888990919293949596979899";
template<typename T>
const char tables<T>::CHAR_256[513] =
"000102030405060708090A0B0C0D0E0F"
"101112131415161718191A1B1C1D1E1F"
"202122232425262728292A2B2C2D2E2F"
"303132333435363738393A3B3C3D3E3F"
"404142434445464748494A4B4C4D4E4F"
"505152535455565758595A5B5C5D5E5F"
"606162636465666768696A6B6C6D6E6F"
"707172737475767778797A7B7C7D7E7F"
"808182838485868788898A8B8C8D8E8F"
"909192939495969798999A9B9C9D9E9F"
"A0A1A2A3A4A5A6A7A8A9AAABACADAEAF"
"B0B1B2B3B4B5B6B7B8B9BABBBCBDBEBF"
"C0C1C2C3C4C5C6C7C8C9CACBCCCDCECF"
"D0D1D2D3D4D5D6D7D8D9DADBDCDDDEDF"
"E0E1E2E3E4E5E6E7E8E9EAEBECEDEEEF"
"F0F1F2F3F4F5F6F7F8F9FAFBFCFDFEFF";
template<typename T>
const char tables<T>::CHAR_UPPER[39] = "0123456789ABCDEFGHIJKLMNOPQRSTUVWXYZBX";
template<typename T>
const char tables<T>::CHAR_LOWER[39] = "0123456789abcdefghijklmnopqrstuvwxyzbx";
template<typename T>
const uint8_t tables<T>::ASCII_TO_INT[80] = {
0,  1,  2,  3,  4,  5,  6,  7,  8,  9,  36, 36, 36, 36, 36, 36, 36, 10, 11, 12, 
13, 14, 15, 16, 17, 18, 19, 20, 21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 
33, 34, 35, 36, 36, 36, 36, 36, 36, 10, 11, 12, 13, 14, 15, 16, 17, 18, 19, 20, 
21, 22, 23, 24, 25, 26, 27, 28, 29, 30, 31, 32, 33, 34, 35, 36, 36, 36, 36, 36};


////////////////////////////////////////////////////////////////////////////////
// number overflow talbe = 36
#define eco_cast_overflow_init(X) \
{\
	0, X/2, X/3, X/4, X/5, X/6, X/7, X/8, X/9, X/10, X/11, X/12, X/13, X/14,\
	X/15, X/16, X/17, X/18, X/19, X/20, X/21, X/22, X/23, X/24, X/25, X/26,\
	X/27, X/28, X/29, X/30, X/31, X/32, X/33, X/34, X/35, X/36\
}
template<typename int_t>
struct overflow
{
	static const int_t MAX[36];
	static const int_t MIN[36];
};
template <typename int_t>
const int_t overflow<int_t>::MAX[36] = 
eco_cast_overflow_init(std::numeric_limits<int_t>::max());
template <typename int_t>
const int_t overflow<int_t>::MIN[36] = 
eco_cast_overflow_init(std::numeric_limits<int_t>::min());


////////////////////////////////////////////////////////////////////////////////
// Parse decimal digits with SWAR: 8 or 4 chars are loaded into one integer and
// handled together. The chars are loaded as a little endian integer (the first
// char is the lowest byte), compiler turns it into one load on little endian
// machine.
inline uint32_t load_4(const char* c)
{
	const uint8_t* p = reinterpret_cast<const uint8_t*>(c);
	return uint32_t{p[0]} | (uint32_t{p[1]} << 8)
		| (uint32_t{p[2]} << 16) | (uint32_t{p[3]} << 24);
}
inline uint64_t load_8(const char* c)
{
	return uint64_t{load_4(c)} | (uint64_t{load_4(c + 4)} << 32);
}

// whether all the chars are in ['0', '9']: the highest bit of a byte is set
// by "+ 0x46" if the char > '9', and by "- 0x30" if the char < '0'.
inline bool is_4_digits(uint32_t x)
{
	return (((x + 0x46464646u) | (x - 0x30303030u)) & 0x80808080u) == 0;
}
inline bool is_8_digits(uint64_t x)
{
	return (((x + 0x4646464646464646ull) | (x - 0x3030303030303030ull))
		& 0x8080808080808080ull) == 0;
}

// digit chars to number: 1 digit -> 2 digits -> 4 digits -> 8 digits.
inline uint32_t to_4_digits(uint32_t x)
{
	x -= 0x30303030u;
	x = (x * 10) + (x >> 8);
	return (((x & 0x00FF00FFu) * 0x00640001u) >> 16) & 0xFFFF;
}
inline uint32_t to_8_digits(uint64_t x)
{
	x -= 0x3030303030303030ull;
	x = (x * 10) + (x >> 8);
	x = (((x & 0x000000FF000000FFull) * 0x000F424000000064ull)
		+ (((x >> 16) & 0x000000FF000000FFull) * 0x0000271000000001ull)) >> 32;
	return static_cast<uint32_t>(x);
}

// Accumulate the leading decimal digits of [c, e) into v without overflow
// check, return the first char that isn't parsed.
// parse_digits_8: 8 digits at a time, as long as there are 8 digits.
// parse_digits_4: 4 digits, if there are 4 digits.
// parse_digits_1: 1 digit at a time, until a char isn't a digit.
eco_inline_force const char* parse_digits_8(
	const char* c, const char* e, uint64_t& v)
{
	for (; e - c >= 8 && is_8_digits(load_8(c)); c += 8)
	{
		v = v * 100000000 + to_8_digits(load_8(c));
	}
	return c;
}
eco_inline_force const char* parse_digits_4(
	const char* c, const char* e, uint64_t& v)
{
	if (e - c >= 4 && is_4_digits(load_4(c)))
	{
		v = v * 10000 + to_4_digits(load_4(c));
		c += 4;
	}
	return c;
}
eco_inline_force const char* parse_digits_1(
	const char* c, const char* e, uint64_t& v)
{
	for (; c < e; ++c)
	{
		const uint32_t d = static_cast<uint8_t>(*c) - uint32_t{'0'};
		if (d > 9) { break; }
		v = v * 10 + d;
	}
	return c;
}

// all the leading digits.
eco_inline_force const char* parse_digits(
	const char* c, const char* e, uint64_t& v)
{
	return parse_digits_1(parse_digits_8(c, e, v), e, v);
}


////////////////////////////////////////////////////////////////////////////////
struct result
{
public:
	// The text is right aligned in the buffer:
	// 1  : fail flag, buff[0].
	// 15 : slack, so that fixed size block can be written in front of text.
	// 67 : the longest text, int64 in base 2: sign + "0B" + 64 digits.
	// 1  : '\0'.
	static const uint32_t capacity = 1 + 15 + 67 + 1;

	inline result() : pos(capacity - 1)
	{
		buff[0] = 0;
		buff[pos] = '\0';
	}

	inline void reset()
	{
		pos = capacity - 1;
		buff[0] = 0;
		buff[pos] = '\0';
	}

	inline void move_front(uint32_t offset)
	{
		pos -= offset;
	}

	inline void set(uint32_t cpos, char c)
	{
		buff[cpos] = c;
	}

	inline char get(uint32_t cpos) const
	{
		return buff[cpos];
	}

	// insert '.' behind the first char: "12345" -> "1.2345"
	inline void edot()
	{
		buff[pos - 1] = buff[pos];
		buff[pos] = '.';
		--pos;
	}

	// insert '.' behind the first n chars: "12345" -> "123.45" (n = 3)
	inline void fdot(uint32_t n)
	{
		memmove(&buff[pos - 1], &buff[pos], n);
		--pos;
		buff[pos + n] = '.';
	}

	inline void remove_prefix_zero()
	{
		for (; (size() > 1 && buff[pos] == '0'); ++pos);
	}

	inline uint32_t size() const
	{
		return (capacity - 1 - pos);
	}

	inline const char* c_str() const
	{
		return &this->buff[pos];
	}

	inline result& fail(eco::bool_t v)
	{
		buff[0] = (char)v;
		return *this;
	}

	inline bool fail() const
	{
		return (buff[0] == 1);
	}

public:
	inline void push_front(char c)
	{
		buff[--pos] = c;
	}

	inline void push_front(const char* s, uint32_t size)
	{
		pos -= size;
		memcpy(&buff[pos], s, size);
	}

public:
	uint32_t 	pos;
	char 		buff[capacity];
};
////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(cast_detail);


////////////////////////////////////////////////////////////////////////////////
enum bool_format
{
    bool_format_01    = 1,
    bool_format_tf    = 2,
	bool_format_yn    = 3,
};


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco);