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
#include <eco/prec.hpp>
#include <stdint.h>
#include <string.h>
#if defined(_MSC_VER)
#include <intrin.h>
#endif


eco_namespace(eco)
////////////////////////////////////////////////////////////////////////////////
// reinterpret the memory of a value as another type of the same size, it is
// the way without undefined behavior, and compiler folds memcpy into a move.
template<typename type_out, typename type_in>
inline type_out bit_cast(const type_in& in)
{
	static_assert(sizeof(type_out) == sizeof(type_in), "size must be equal");
	type_out out;
	memcpy(&out, &in, sizeof(out));
	return out;
}


////////////////////////////////////////////////////////////////////////////////
template <typename float_t>
struct ieee_754;

template<> struct ieee_754<float>
{
	typedef uint32_t uint_t;
    // 32 = 1(sign) + 8(exponent) + 23(significand)
    static const int32_t  bits      = 32;
    static const int32_t  bits_e    = 8;
    static const int32_t  bits_f    = 23;
    // = 2 ^ (bits_e - 1) - 1, so exponent in (-126, 127)
    static const int32_t  bias_e    = 127;
    // = bias_e + bits_f
    static const int32_t  bias_all  = 150;
    static const uint64_t hide_f    = (uint64_t(1) << bits_f); 
};

template<> struct ieee_754<double>
{
	typedef uint64_t uint_t;
    // 64 = 1(sign) + 11(exponent) + 52(significand)
    static const int32_t  bits      = 64;
    static const int32_t  bits_e    = 11;
    static const int32_t  bits_f    = 52;
    // = 2 ^ (bits_e - 1) - 1, so exponent in (-1022, 1023)
    static const int32_t  bias_e    = 1023;
    // = bias_e + bits_f
    static const int32_t  bias_all  = 1075;
    static const uint64_t hide_f    = (uint64_t(1) << bits_f);
};

template<typename float_t>
struct ieee_754_value
{
    typedef eco::ieee_754<float_t> ieee_754_t;
    typedef eco::ieee_754_value<float_t> ieee_754_value_t;

    // binary:  v = (+/-) f * 2^e;
    int32_t  s;     // sign
    int32_t  e;     // exponent
    uint64_t f;     // significand
    
    inline ieee_754_value() : s(0), e(0), f(0) {}

    inline ieee_754_value(int32_t e, uint64_t f) :s(0), e(e), f(f) {}
    
    inline ieee_754_value(float_t v)
    {
        typedef typename ieee_754_t::uint_t uint_t;
        const uint_t bits = eco::bit_cast<uint_t>(v);
        // sign | exponent | significand
        this->s = static_cast<int32_t>(bits >> (ieee_754_t::bits - 1));
        this->e = static_cast<int32_t>(
            (bits >> ieee_754_t::bits_f) & ((1u << ieee_754_t::bits_e) - 1));
        this->f = bits & (ieee_754_t::hide_f - 1);
    }

    inline bool_t zero() const
    {
        return this->f == 0 && this->e == 0;
    }

    inline bool_t inf() const
    {
        return this->f == 0 && this->e == (1 << ieee_754_t::bits_e) - 1;
    }

    inline bool_t nan() const
    {
        return this->f != 0 && this->e == (1 << ieee_754_t::bits_e) - 1;
    }
    
    // not infinity and not nan.
    inline bool_t finite() const
    {
        return this->e != (1 << ieee_754_t::bits_e) - 1;
    }

    inline bool_t sign() const
    {
        return this->s != 0;
    }

    // normal number: the exponent bits aren't all 0 (zero and subnormal) or
    // all 1 (infinity and nan), one compare covers both.
    inline bool_t normal() const
    {
        return static_cast<uint32_t>(this->e - 1)
            < (1u << ieee_754_t::bits_e) - 2;
    }

public:
    inline void normalize()
    {
        // nomalized float
        if (this->e != 0)
        {
            this->f += ieee_754_t::hide_f;
            this->e -= ieee_754_t::bias_all;
            return ;
        }
        // denomalized float
        this->e = 1 - ieee_754_t::bias_all;
    }

    inline void precision(ieee_754_value_t& mp, ieee_754_value_t& mm)
    {
        // [A]
        mp.f = mm.f = 1;
        mp.e = mm.e = this->e - 1;  // * 0.5
        // [B]
        if (this->f == ieee_754_t::hide_f)
        {
            mm.e = this->e - 1;     // * 0.5
        }
    }
};
typedef ieee_754_value<float>  float_t;
typedef ieee_754_value<double> double_t;


////////////////////////////////////////////////////////////////////////////////
// integer
template<typename int_t>
inline eco::bool_t signed_int()
{
    return static_cast<int_t>(-1) < 0;
}
inline eco::bool_t little_endian()
{
	// the lowest byte is stored first.
	const uint16_t v = 1;
	return *reinterpret_cast<const uint8_t*>(&v) == 1;
}
inline eco::bool_t big_endian()
{
	return !little_endian();
}
// floor(log2(n)): index of the highest bit in long long, n must not be 0.
inline uint32_t log2ll(uint64_t n)
{
#if defined(__GNUC__)
    // "63 ^ clz" is folded into one "bsr" instruction.
    return 63u ^ static_cast<uint32_t>(__builtin_clzll(n));
#elif defined(_MSC_VER) && defined(_WIN64)
    unsigned long r = 0;
    _BitScanReverse64(&r, n);
    return static_cast<uint32_t>(r);
#elif defined(_MSC_VER)
    unsigned long r = 0;
    if (_BitScanReverse(&r, static_cast<unsigned long>(n >> 32)))
    {
        return static_cast<uint32_t>(r) + 32;
    }
    _BitScanReverse(&r, static_cast<unsigned long>(n));
    return static_cast<uint32_t>(r);
#else
    // binary search method
    uint32_t r = 0;
    if (n >> 32) { r += 32; n >>= 32; }
    if (n >> 16) { r += 16; n >>= 16; }
    if (n >> 8)  { r += 8;  n >>= 8;  }
    if (n >> 4)  { r += 4;  n >>= 4;  }
    if (n >> 2)  { r += 2;  n >>= 2;  }
    return r + static_cast<uint32_t>(n >> 1);
#endif
}
// count leading zeros in long long: clzll(0) = 64.
inline uint32_t clzll(uint64_t n)
{
    return (n == 0) ? 64u : 63u - log2ll(n);
}
// count highest bit in long long: the bits of n, chbll(0) = 0.
inline uint32_t chbll(uint64_t n)
{
    return (n == 0) ? 0u : log2ll(n) + 1u;
}
// base = 2^shift: return shift, or 0 if base isn't a power of two (or < 2).
inline uint32_t to_base_shift(uint32_t base)
{
	return (base < 2 || (base & (base - 1)) != 0) ? 0u : log2ll(base);
}
inline eco::bool_t power_of_two(uint64_t align)
{
    return (align & (align - 1)) == 0;
}
inline size_t align_up(size_t size, size_t align = sizeof(void*))
{
    return (size + (align - 1)) & ~(align - 1);
}
inline uint32_t align_power_of_two(uint32_t align)
{
    // if align is a "power of two"
    if (power_of_two(align)) { return align; }

    // if align is not a "power of two", adjust it
    const uint32_t max_align = 256;
    const uint32_t min_align = 4;
    if (align <= min_align) { return min_align; }
    if (align >= max_align) { return max_align; }

    // the next power of two
    return 1u << chbll(align);
}
inline uint32_t chbll_ge(uint32_t value)
{
    return power_of_two(value) ? chbll(value) : chbll(value) + 1; 
}
////////////////////////////////////////////////////////////////////////////////
// 10^n in long long, n in [0, 19].
inline uint64_t pow10ll(uint32_t n)
{
    static const uint64_t table[] = {
        1ULL,
        10ULL,
        100ULL,
        1000ULL,
        10000ULL,
        100000ULL,
        1000000ULL,
        10000000ULL,
        100000000ULL,
        1000000000ULL,
        10000000000ULL,
        100000000000ULL,
        1000000000000ULL,
        10000000000000ULL,
        100000000000000ULL,
        1000000000000000ULL,
        10000000000000000ULL,
        100000000000000000ULL,
        1000000000000000000ULL,
        10000000000000000000ULL };
    return table[n];
}
// count decimal digits: 0 -> 1, 9 -> 1, 10 -> 2, UINT32_MAX -> 10. One table
// lookup and one add, no branch. idea: https://lemire.me/blog/2021/06/03/
// computing-the-number-of-digits-of-an-integer-even-faster
// v has "i + 1" bits, and "d - 1" or "d" digits: table[i] = (d << 32) -
// 10^(d-1), the add carries into the high 32 bits only if v >= 10^(d-1).
inline uint32_t decimal_digits(uint32_t v)
{
    static const uint64_t table[32] = {
        4294967296ull,  4294967296ull,  4294967296ull,  8589934582ull,
        8589934592ull,  8589934592ull,  12884901788ull, 12884901888ull,
        12884901888ull, 17179868184ull, 17179869184ull, 17179869184ull,
        17179869184ull, 21474826480ull, 21474836480ull, 21474836480ull,
        25769703776ull, 25769803776ull, 25769803776ull, 30063771072ull,
        30064771072ull, 30064771072ull, 30064771072ull, 34349738368ull,
        34359738368ull, 34359738368ull, 38554705664ull, 38654705664ull,
        38654705664ull, 41949672960ull, 42949672960ull, 42949672960ull };
    return static_cast<uint32_t>((v + table[log2ll(v | 1)]) >> 32);
}
// count decimal digits: 0 -> 1, 9 -> 1, 10 -> 2, UINT64_MAX -> 20. The trick
// of uint32_t needs an add of more than 64 bits here, so it is one multiply
// and one compare, no branch.
inline uint32_t decimal_digits(uint64_t v)
{
    // t = floor(bits * log10(2)), log10(2) ~= 1233 / 4096, exact for bits <=
    // 64; "v | 1" is only used here, so that "bsr" works in place and has no
    // false dependency on another register.
    const uint64_t x = v | 1;
    const uint32_t t = ((log2ll(x) + 1) * 1233u) >> 12;
    // v has t or t + 1 digits.
    return t + static_cast<uint32_t>(x >= pow10ll(t));
}


////////////////////////////////////////////////////////////////////////////////
// double
inline eco::bool_t sign(double v)
{
	return (eco::bit_cast<uint64_t>(v) >> 63) != 0;
}

inline eco::bool_t inf(double v)
{
	// exponent is all 1 and significand is 0; the sign is shifted out.
	return (eco::bit_cast<uint64_t>(v) << 1) == (uint64_t(0x7FF) << 53);
}

inline eco::bool_t nan(double v)
{
	// exponent is all 1 and significand isn't 0.
	return (eco::bit_cast<uint64_t>(v) << 1) > (uint64_t(0x7FF) << 53);
}


////////////////////////////////////////////////////////////////////////////////
eco_namespace_end(eco);