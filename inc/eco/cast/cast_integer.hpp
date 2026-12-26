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
#include <eco/cast/cast_def.hpp>
#include <eco/type/number.hpp>
#if defined(__SSE2__) || defined(_M_X64)
#define eco_cast_sse2
#include <emmintrin.h>
#endif


eco_namespace(eco);
////////////////////////////////////////////////////////////////////////////////
class integer_format
{
public:
	inline integer_format()
		: int_chars(eco::cast_detail::tables<>::CHAR_UPPER)
		, positive(0), base(10), hold(' '), width(0)
	{}

	inline integer_format(uint8_t base, uint8_t width, char hold)
		: int_chars(eco::cast_detail::tables<>::CHAR_UPPER)
		, positive(0), base(base), hold(hold), width(width)
	{}

	inline integer_format& lower(bool_t v)
	{
		int_chars = v 
			? eco::cast_detail::tables<>::CHAR_LOWER
			: eco::cast_detail::tables<>::CHAR_UPPER;
		return *this;
	}

	inline bool_t lower() const
	{
		return int_chars == eco::cast_detail::tables<>::CHAR_LOWER;
	}

public:
	const char* int_chars;	
	uint8_t positive;
	uint8_t base;
	uint8_t hold;
	uint8_t width;
};


////////////////////////////////////////////////////////////////////////////////
// 16 decimal digits: they are computed in parallel (SSE2) and stay in one
// register, so that they can be counted and moved without touching memory.
// SSE2 is always there on x64, or else the digits are computed by put_8.
// The kernel is the one of https://github.com/vitaut/zmij (to_digits), see
// LICENSE-THIRD-PARTY.
class decimal_digits_16
{
public:
	// the high and the low 8 digits: h and l are in [0, 10^8).
	eco_inline_force decimal_digits_16(uint32_t h, uint32_t l);

	// write the 16 digits.
	eco_inline_force void store(char* p) const;

	// write 17 chars: the first n digits, one char for '.' (it isn't written)
	// and the other digits, n in [0, 16].
	eco_inline_force void store_split(char* p, uint32_t n) const;

	// one bit for each digit: bit i is 1 if the digit i isn't '0', the digit
	// 0 is the highest one.
	eco_inline_force uint32_t nonzero() const;

private:
#ifdef eco_cast_sse2
	__m128i m_text;
#else
	char m_text[16];
#endif
};


////////////////////////////////////////////////////////////////////////////////
// Decimal kernels: write digits to raw memory, no state.
// 1. two digits come from one table lookup (CHAR_100).
// 2. "multiply & shift" replaces division.
// 3. chunks of fixed width (2/4/8 digits) are written without any branch on
// the digit count: the leading zeros are dropped by the returned digit count.
class integer_to_string_decimal
{
public:
	// write v as 2 digits: v in [0, 99].
	static inline void put_2(char* p, uint32_t v)
	{
		memcpy(p, &eco::cast_detail::tables<>::CHAR_100[v * 2], 2);
	}

	// write v as 4 digits: v in [0, 9999].
	static inline void put_4(char* p, uint32_t v)
	{
		// v / 100 = (v * 5243) >> 19, exact when v < 43699.
		const uint32_t h = (v * 5243) >> 19;
		put_2(p, h);
		put_2(p + 2, v - h * 100);
	}

	// write v as 8 digits: v in [0, 99999999].
	static inline void put_8(char* p, uint32_t v)
	{
		// the two halves don't depend on each other: cpu runs them parallel.
		const uint32_t h = v / 10000;
		put_4(p, h);
		put_4(p + 4, v - h * 10000);
	}

	// write v right aligned in front of "end", return the digit count: the
	// text is [end - count, end). It always writes chunks of fixed width,
	// so 10 chars (uint32_t) or 20 chars (uint64_t) in front of "end" must be
	// writable.
	// never inline: the kernel is big, the call is cheaper than the bloat.
	static eco_inline_never uint32_t put(char* end, uint32_t v)
	{
		if (v < 100000000)
		{
			put_8(end - 8, v);
			return eco::decimal_digits(v);
		}
		// 9 or 10 digits
		const uint32_t h = v / 100000000;
		put_8(end - 8, v - h * 100000000);
		put_2(end - 10, h);
		return 9 + (h >= 10);
	}

	static eco_inline_never uint32_t put(char* end, uint64_t v)
	{
		if (v < 100000000)
		{
			put_8(end - 8, static_cast<uint32_t>(v));
			return eco::decimal_digits(static_cast<uint32_t>(v));
		}
		// 9 ~ 20 digits: 4 + 8 + 8
		const uint64_t h = v / 100000000;
		const uint32_t t = static_cast<uint32_t>(h / 100000000);
		put_4(end - 20, t);
		decimal_digits_16(static_cast<uint32_t>(h - uint64_t{t} * 100000000),
			static_cast<uint32_t>(v - h * 100000000)).store(end - 16);
		return eco::decimal_digits(v);
	}
};


////////////////////////////////////////////////////////////////////////////////
#ifdef eco_cast_sse2
inline decimal_digits_16::decimal_digits_16(uint32_t h, uint32_t l)
{
	// 2 * 8 digits -> 4 * 4 digits: v + (2^32 - 10^4) * (v / 10^4) is
	// "v % 10^4" in the low 32 bits and "v / 10^4" in the high 32 bits.
	const __m128i x8 = _mm_unpacklo_epi64(
		_mm_cvtsi32_si128(static_cast<int>(l)),
		_mm_cvtsi32_si128(static_cast<int>(h)));
	const __m128i q8 = _mm_srli_epi64(
		_mm_mul_epu32(x8, _mm_set1_epi64x(109951163)), 40);
	const __m128i x4 = _mm_shuffle_epi32(_mm_add_epi64(x8,
		_mm_mul_epu32(q8, _mm_set1_epi64x((1ll << 32) - 10000))),
		_MM_SHUFFLE(0, 1, 2, 3));
	// -> 8 * 2 digits
	const __m128i q4 = _mm_srli_epi16(
		_mm_mulhi_epu16(x4, _mm_set1_epi32(5243)), 3);
	const __m128i r4 = _mm_sub_epi16(
		x4, _mm_mullo_epi16(q4, _mm_set1_epi32(100)));
	const __m128i x2 = _mm_or_si128(_mm_slli_epi32(r4, 16), q4);
	// -> 16 digits: (x << 8) - (10 * 256 - 1) * (x / 10)
	const __m128i q2 = _mm_mulhi_epu16(x2, _mm_set1_epi16(6554));
	const __m128i x1 = _mm_sub_epi16(_mm_slli_epi16(x2, 8),
		_mm_mullo_epi16(q2, _mm_set1_epi16(2559)));
	m_text = _mm_or_si128(x1, _mm_set1_epi8('0'));
}

inline void decimal_digits_16::store(char* p) const
{
	_mm_storeu_si128(reinterpret_cast<__m128i*>(p), m_text);
}

inline void decimal_digits_16::store_split(char* p, uint32_t n) const
{
	// mask: the first n bytes are 0xFF.
	alignas(16) static const int8_t masks[32] = {
		-1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1, -1 };
	const __m128i mask = _mm_loadu_si128(
		reinterpret_cast<const __m128i*>(&masks[16 - n]));
	store(p + 1);
	_mm_storeu_si128(reinterpret_cast<__m128i*>(p), _mm_or_si128(
		_mm_and_si128(mask, m_text),
		_mm_andnot_si128(mask, _mm_slli_si128(m_text, 1))));
}

inline uint32_t decimal_digits_16::nonzero() const
{
	return static_cast<uint32_t>(_mm_movemask_epi8(
		_mm_cmpgt_epi8(m_text, _mm_set1_epi8('0'))));
}
#else
inline decimal_digits_16::decimal_digits_16(uint32_t h, uint32_t l)
{
	integer_to_string_decimal::put_8(m_text, h);
	integer_to_string_decimal::put_8(m_text + 8, l);
}

inline void decimal_digits_16::store(char* p) const
{
	memcpy(p, m_text, 16);
}

inline void decimal_digits_16::store_split(char* p, uint32_t n) const
{
	memcpy(p + 1, m_text, 16);
	memcpy(p, m_text, n);
}

inline uint32_t decimal_digits_16::nonzero() const
{
	uint32_t mask = 0;
	for (uint32_t i = 0; i < 16; ++i)
	{
		mask |= static_cast<uint32_t>(m_text[i] != '0') << i;
	}
	return mask;
}
#endif


////////////////////////////////////////////////////////////////////////////////
class integer_to_string
{
	typedef integer_to_string this_t;
	typedef eco::cast_detail::result result_t;

public:
	inline integer_to_string()
	{}

	inline integer_to_string& format(uint8_t base, uint8_t width, char hold)
	{
		m_format.base = base;
		m_format.width = width;
		m_format.hold = hold;
		return *this;
	}
	inline integer_to_string& lower(eco::bool_t v)
	{
		m_format.lower(v);
		return *this;
	}
	inline integer_to_string& base(uint8_t v)
	{
		m_format.base = v;
		return *this;
	}
	inline integer_to_string& width(uint8_t v)
	{
		m_format.width = v;
		return *this;
	}
	inline integer_to_string& hold(uint8_t v)
	{
		m_format.hold = v;
		return *this;
	}
	inline integer_to_string& positive(eco::bool_t v)
	{
		m_format.positive = (v != 0);
		return *this;
	}

	// Cast the integer to text: [hold][sign][prefix]digits, the text is
	// r.c_str() with r.size() chars; r.fail() if the base isn't in [2, 36].
	// The wrappers are always inlined, so that a constant format is folded.
	eco_inline_force this_t& cast(int32_t v, result_t& r)
	{
		// negate the unsigned value: it is also right for INT32_MIN.
		const uint32_t u = static_cast<uint32_t>(v);
		return do_cast<uint32_t>(v < 0 ? 0u - u : u, v < 0, r);
	}

	eco_inline_force this_t& cast(uint32_t v, result_t& r)
	{
		return do_cast<uint32_t>(v, false, r);
	}

	eco_inline_force this_t& cast(int64_t v, result_t& r)
	{
		const uint64_t u = static_cast<uint64_t>(v);
		return do_cast<uint64_t>(v < 0 ? 0ull - u : u, v < 0, r);
	}

	eco_inline_force this_t& cast(uint64_t v, result_t& r)
	{
		return do_cast<uint64_t>(v, false, r);
	}

private:
	// the longest text (67 chars) + slack of the block write (15 chars).
	static_assert(result_t::capacity >= 1 + 15 + 67 + 1,
		"result buffer is too small");

	template<typename uint_t>
	eco_inline_force this_t& do_cast(uint_t v, bool negative, result_t& r)
	{
		// reset the result: the text is written from back to front.
		uint32_t pos = result_t::capacity - 1;
		r.buff[0] = 0;
		r.buff[pos] = '\0';

		if (eco_likely(m_format.base == 10))
		{
			pos -= integer_to_string_decimal::put(&r.buff[pos], v);
		}
		else
		{
			pos = put_base(v, r);
			if (pos == 0)
			{
				r.pos = result_t::capacity - 1;
				r.fail(true);
				return *this;
			}
		}

		// sign: "+/-"
		if (negative)
		{
			r.buff[--pos] = '-';
		}
		else if (m_format.positive)
		{
			r.buff[--pos] = '+';
		}

		// placeholder: "0000x123" "   0x123"
		if (m_format.width > 0)
		{
			pos = put_hold(r, pos);
		}
		r.pos = pos;
		return *this;
	}

	// fill the placeholder in front of the text, return the new position.
	inline uint32_t put_hold(result_t& r, uint32_t pos) const
	{
		// the buffer holds a text of 67 chars at most.
		const uint32_t width_max = result_t::capacity - 17;
		const uint32_t width = (m_format.width < width_max)
			? m_format.width : width_max;
		const uint32_t begin = result_t::capacity - 1 - width;
		if (pos > begin)
		{
			// fill blocks of 16 chars, it is faster than a loop of chars or
			// memset of variable size; the last block may write 15 chars in
			// front of "begin": the slack of the buffer.
			const uint64_t block = 0x0101010101010101ull * m_format.hold;
			do
			{
				pos -= 16;
				memcpy(&r.buff[pos], &block, 8);
				memcpy(&r.buff[pos + 8], &block, 8);
			} while (pos > begin);
			pos = begin;
		}
		return pos;
	}

	// write a byte as 2 hex digits: "lower" is 0x2020 for lower case.
	static inline void put_hex_2(char* p, uint32_t v, uint16_t lower)
	{
		uint16_t c;
		memcpy(&c, &eco::cast_detail::tables<>::CHAR_256[v * 2], 2);
		c |= lower;		// 'A' | 0x20 = 'a', digits aren't changed.
		memcpy(p, &c, 2);
	}

	static inline void put_hex_8(char* p, uint32_t v, uint16_t lower)
	{
		put_hex_2(p + 6, v & 0xFF, lower);
		put_hex_2(p + 4, (v >> 8) & 0xFF, lower);
		put_hex_2(p + 2, (v >> 16) & 0xFF, lower);
		put_hex_2(p, v >> 24, lower);
	}

	// base != 10: write prefix and digits, return the position of the text,
	// return 0 if the base is invalid.
	template<typename uint_t>
	inline uint32_t put_base(uint_t v, result_t& r) const
	{
		const eco::integer_format f = m_format;
		char* p = &r.buff[result_t::capacity - 1];
		if (f.base == 16)
		{
			// write all the 8 or 16 digits without branch, the leading
			// zeros are dropped by the digit count.
			const uint16_t lower = f.lower() ? 0x2020 : 0;
			put_hex_8(p - 8, static_cast<uint32_t>(v), lower);
			if (sizeof(uint_t) > 4)
			{
				put_hex_8(p - 16,
					static_cast<uint32_t>(static_cast<uint64_t>(v) >> 32), lower);
			}
			p -= (eco::log2ll(v | 1) >> 2) + 1;
			*--p = f.int_chars[37];
			*--p = '0';
			return static_cast<uint32_t>(p - r.buff);
		}
		if (f.base < 2 || f.base > 36)
		{
			return 0;
		}

		const uint32_t shift = to_base_shift(f.base);
		if (shift > 0)
		{
			// base = 2^x
			const uint32_t mask = f.base - 1u;
			do
			{
				*--p = f.int_chars[v & mask];
				v >>= shift;
			} while (v > 0);
		}
		else
		{
			// base != 2^x: 64 bit division is slow, it is only used for the
			// part that is out of 32 bit.
			for (; v > 0xFFFFFFFFu; v /= f.base)
			{
				*--p = f.int_chars[v % f.base];
			}
			uint32_t w = static_cast<uint32_t>(v);
			const uint32_t base = f.base;
			do
			{
				const uint32_t q = w / base;
				*--p = f.int_chars[w - q * base];
				w = q;
			} while (w > 0);
		}

		// prefix: "0B/0"
		if (f.base == 8)
		{
			*--p = '0';
		}
		else if (f.base == 2)
		{
			*--p = f.int_chars[36];
			*--p = '0';
		}
		return static_cast<uint32_t>(p - r.buff);
	}

private:
	eco::integer_format m_format;
};


////////////////////////////////////////////////////////////////////////////////
template<typename int_t>
class string_to_integer
{
	static_assert(sizeof(int_t) >= 4);
private:
	// parse the base of number [c, e), base 0 is detected by the prefix:
	// "0x1F" is 16, "0b101" is 2, "017" is 8, or else it is 10.
	// return the size of the prefix "0x/0b", -1 if the base is invalid.
	static inline int base(const char* c, const char* e, int& b)
	{
		if (b == 0)
		{
			b = 10;
			if (*c == '0')
			{
				b = 8;
				// it is a prefix only if a digit follows it: "0x" is the
				// number 0 in front of the invalid char 'x'.
				if (e - c > 2)
				{
					const char p = static_cast<char>(c[1] | 0x20);
					const uint32_t d = eco::cast_detail::tables<>::to_int(c[2]);
					if (p == 'x' && d < 16) { b = 16; return 2; }
					if (p == 'b' && d < 2)  { b = 2;  return 2; }
				}
			}
			return 0;
		}
		return (b < 2 || b > 36) ? -1 : 0;
	}

	// accumulate the digits of [c, e) into v without overflow check, return
	// the first char that isn't a digit.
	static eco_inline_force const char* digits_n(
		const char* c, const char* e, uint32_t base, uint64_t& v)
	{
		for (; c < e; ++c)
		{
			const uint32_t d = eco::cast_detail::tables<>::to_int(*c);
			if (d >= base) { break; }
			v = v * base + d;
		}
		return c;
	}

	static eco_inline_force const char* digits(
		const char* c, const char* e, uint32_t base, uint64_t& v)
	{
		// the common bases have their own loop of constant base.
		if (base == 10) { return eco::cast_detail::parse_digits(c, e, v); }
		if (base == 16) { return digits_n(c, e, 16, v); }
		return digits_n(c, e, base, v);
	}

	// slow path: the string has more than "safe" chars, exp: "000000...123",
	// overflow number, or number in front of other text. The first "safe"
	// digits are still accumulated without check.
	// return NULL if the number overflows uint64_t.
	static eco_inline_never const char* digits_long(
		const char* c, const char* e, uint32_t base, uint32_t safe, uint64_t& value)
	{
		uint64_t v = 0;
		const char* const safe_end = c + safe;
		c = digits(c, safe_end, base, v);
		if (c == safe_end)
		{
			const uint64_t over = eco::cast_detail::overflow<uint64_t>::MAX[base - 1];
			for (; c < e; ++c)
			{
				const uint32_t d = eco::cast_detail::tables<>::to_int(*c);
				if (d >= base) { break; }
				if (v > over || v * base > UINT64_MAX - d) { return NULL; }
				v = v * base + d;
			}
		}
		value = v;
		return c;
	}

	// parse the number [c, e): the absolute value is accumulated in uint64_t,
	// and "safe" digits can't overflow it, so the hot loop has no overflow
	// check, the range of int_t is checked only once at last.
	inline int do_number(const char* c, const char* e, uint32_t base, bool negative)
	{
		// max digits that can't overflow uint64_t: 64 / (bits of a digit).
		static const uint8_t safe_digits[7] = { 0, 64, 32, 21, 16, 12, 10 };
		const uint32_t safe = (base == 10)
			? 19 : safe_digits[eco::chbll(base - 1)];

		uint64_t v = 0;
		if (eco_likely(static_cast<size_t>(e - c) <= safe))
		{
			c = digits(c, e, base, v);
		}
		else
		{
			// "v" isn't passed by reference: it must stay in register.
			uint64_t w = 0;
			c = digits_long(c, e, base, safe, w);
			v = w;
		}

		// overflow: max of negative number is "max + 1".
		const uint64_t limit = static_cast<uint64_t>(
			std::numeric_limits<int_t>::max()) + negative;
		if (eco_unlikely(c == NULL || v > limit))
		{
			this->value = negative
				? std::numeric_limits<int_t>::min()
				: std::numeric_limits<int_t>::max();
			return -5;
		}
		this->value = static_cast<int_t>(negative ? 0 - v : v);
		// invalid char
		if (eco_unlikely(c < e))
		{
			this->end = c;
			return -4;
		}
		return 0;
	}

	// cast algorithm
	inline int do_cast(const eco::string_view& v, int base = 0)
	{
		// skip whitespace/tab/enter char or v.c_str() is null
		const char* c = v.c_str();
		const char* e = v.c_end();
		for (; c < e && eco::empty(*c); ++c) {}
		if (c >= e) { return -1; }

		// parse negative sign
		int negative =  (*c == '-');
		c += static_cast<int>(*c == '+' || negative);
		if (c >= e) { return -1; }

		// negative number must cast to the signed integer
		// exp: "-33 can't cast to uint32_t"
		if (!eco::signed_int<int_t>() && negative) { return -2; }

		// parse integer base: 16/10/8/2, and skip the prefix "0x/0b"
		int pos = this->base(c, e, base);
		if (pos < 0) { return -3; }
		
		// cast number
		return do_number(c + pos, e, static_cast<uint32_t>(base), negative != 0);
	}

public:
	inline string_to_integer(const eco::string_view& v, int base = 0)
	{
		this->error = do_cast(v, base);
	}

	inline eco::bool_t cast(const eco::string_view& v, int base = 0)
	{
		this->value = 0;
		this->end   = NULL;
		this->error = do_cast(v, base);
		return this->error == 0;
	}

	static inline const char* next(const char* c, int base)
	{
		for (; *c != 0; ++c)
		{
			int d = eco::cast_detail::tables<>::to_int(*c);
			if (d < base) { break; }
		}
		return *c == 0 ? NULL : c;
	}

	inline const char* error_message() const
	{
		switch (this->error)
		{
		case -1: return "string number is empty";
		case -2: return "signed number match with unsigned type";
		case -3: return "base must be 0, or in [2, 36]";
		case -4: return "string has invalid number char";
		case -5: return "string number is too large";
		}
		return "";
	}

	// cast result
	int_t 		value = 0;
	int  	    error = 0;
	const char* end = NULL;
};
////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco);
