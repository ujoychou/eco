#pragma once
/*******************************************************************************
@ name
    cast_float_ryu.hpp

@ function
    Ryu algorithm: convert an IEEE 754 float to the shortest round-trip
    decimal representation. Only the f2d core is ported here; formatting
    (to_chars) is intentionally left to the caller.

@ reference
    Ulf Adams, "Ryu: Fast Float-to-String Conversion", PLDI 2018.
    https://dl.acm.org/doi/10.1145/3192366.3192369

@ note
    The lookup tables are copied verbatim from the upstream C implementation
    (f2s_full_table.h).

--------------------------------------------------------------------------------
@ [2026-10-23] ujoy created

--------------------------------------------------------------------------------
* copyright(c) 2024 - 2027, ujoy, reserved all right.

*******************************************************************************/
#include <cstdint>
#include <cstring>


namespace eco {
namespace ryu_detail {
////////////////////////////////////////////////////////////////////////////////
// Classification of a decoded floating-point value.
enum class decimal_kind : uint8_t
{
    finite,
    zero,
    infinity,
    nan
};


////////////////////////////////////////////////////////////////////////////////
// Result of the shortest-conversion core. "value" is represented as
// (-1)^negative * mantissa * 10^exponent.
struct decimal
{
    uint64_t     mantissa;
    int32_t      exponent;
    bool         negative;
    decimal_kind kind;
};


////////////////////////////////////////////////////////////////////////////////
// IEEE 754 binary32 shortest decimal conversion.
// The unified entry takes a double; the value is narrowed to float first.
class float_to_decimal
{
public:
    struct result
    {
        uint32_t mantissa;
        int32_t  exponent;
    };

    static inline decimal cast(float value)
    {
        return decode(to_bits(value));
    }

    static inline decimal cast(double value)
    {
        return decode(to_bits(static_cast<float>(value)));
    }

    // Core Ryu conversion. The caller must pass a finite, non-zero value.
    static inline result f2d(uint32_t ieee_mantissa, uint32_t ieee_exponent)
    {
        int32_t  e2;
        uint32_t m2;
        if (ieee_exponent == 0)
        {
            e2 = 1 - kBias - kMantissaBits - 2;
            m2 = ieee_mantissa;
        }
        else
        {
            e2 = static_cast<int32_t>(ieee_exponent)
                - kBias - kMantissaBits - 2;
            m2 = (1u << kMantissaBits) | ieee_mantissa;
        }
        const bool even = (m2 & 1u) == 0;
        const bool accept_bounds = even;

        // Step 2: interval of valid decimal representations.
        const uint32_t mv = 4u * m2;
        const uint32_t mp = mv + 2u;
        const uint32_t mm_shift =
            (ieee_mantissa != 0 || ieee_exponent <= 1) ? 1u : 0u;
        const uint32_t mm = mv - 1u - mm_shift;

        uint32_t vr;
        uint32_t vp;
        uint32_t vm;
        int32_t  e10;
        bool     vm_trailing_zeros = false;
        bool     vr_trailing_zeros = false;
        uint8_t  last_removed_digit = 0;

        // Step 3: convert to a decimal power base.
        if (e2 >= 0)
        {
            const uint32_t q = log10_pow2(e2);
            e10 = static_cast<int32_t>(q);
            const int32_t k = kPow5InvBitcount
                + pow5_bits(static_cast<int32_t>(q)) - 1;
            const int32_t i = -e2 + static_cast<int32_t>(q) + k;
            vr = mul_pow5_inv_div_pow2(mv, q, i);
            vp = mul_pow5_inv_div_pow2(mp, q, i);
            vm = mul_pow5_inv_div_pow2(mm, q, i);

            if (q != 0 && (vp - 1u) / 10u <= vm / 10u)
            {
                const int32_t l = kPow5InvBitcount
                    + pow5_bits(static_cast<int32_t>(q - 1u)) - 1;
                last_removed_digit = static_cast<uint8_t>(
                    mul_pow5_inv_div_pow2(mv, q - 1u,
                        -e2 + static_cast<int32_t>(q) - 1 + l) % 10u);
            }
            if (q <= 9)
            {
                if (mv % 5u == 0)
                {
                    vr_trailing_zeros = multiple_of_pow5_32(mv, q);
                }
                else if (accept_bounds)
                {
                    vm_trailing_zeros = multiple_of_pow5_32(mm, q);
                }
                else
                {
                    vp -= multiple_of_pow5_32(mp, q) ? 1u : 0u;
                }
            }
        }
        else
        {
            const uint32_t q = log10_pow5(-e2);
            e10 = static_cast<int32_t>(q) + e2;
            const int32_t i = -e2 - static_cast<int32_t>(q);
            const int32_t k = pow5_bits(i) - kPow5Bitcount;
            int32_t j = static_cast<int32_t>(q) - k;
            vr = mul_pow5_div_pow2(mv, static_cast<uint32_t>(i), j);
            vp = mul_pow5_div_pow2(mp, static_cast<uint32_t>(i), j);
            vm = mul_pow5_div_pow2(mm, static_cast<uint32_t>(i), j);

            if (q != 0 && (vp - 1u) / 10u <= vm / 10u)
            {
                j = static_cast<int32_t>(q) - 1
                    - (pow5_bits(i + 1) - kPow5Bitcount);
                last_removed_digit = static_cast<uint8_t>(
                    mul_pow5_div_pow2(mv, static_cast<uint32_t>(i + 1),
                                      j) % 10u);
            }
            if (q <= 1)
            {
                vr_trailing_zeros = true;
                if (accept_bounds)
                {
                    vm_trailing_zeros = mm_shift == 1;
                }
                else
                {
                    --vp;
                }
            }
            else if (q < 31)
            {
                vr_trailing_zeros = multiple_of_pow2_32(mv, q - 1);
            }
        }

        // Step 4: find the shortest representation in [vm, vp].
        int32_t removed = 0;
        uint32_t output;
        if (vm_trailing_zeros || vr_trailing_zeros)
        {
            while (vp / 10u > vm / 10u)
            {
                vm_trailing_zeros &= vm % 10u == 0;
                vr_trailing_zeros &= last_removed_digit == 0;
                last_removed_digit = static_cast<uint8_t>(vr % 10u);
                vr /= 10u;
                vp /= 10u;
                vm /= 10u;
                ++removed;
            }
            if (vm_trailing_zeros)
            {
                while (vm % 10u == 0)
                {
                    vr_trailing_zeros &= last_removed_digit == 0;
                    last_removed_digit = static_cast<uint8_t>(vr % 10u);
                    vr /= 10u;
                    vp /= 10u;
                    vm /= 10u;
                    ++removed;
                }
            }
            if (vr_trailing_zeros && last_removed_digit == 5
                && vr % 2u == 0)
            {
                last_removed_digit = 4;
            }
            const bool round_up =
                (vr == vm && (!accept_bounds || !vm_trailing_zeros))
                || last_removed_digit >= 5;
            output = vr + (round_up ? 1u : 0u);
        }
        else
        {
            while (vp / 10u > vm / 10u)
            {
                last_removed_digit = static_cast<uint8_t>(vr % 10u);
                vr /= 10u;
                vp /= 10u;
                vm /= 10u;
                ++removed;
            }
            const bool round_up = vr == vm || last_removed_digit >= 5;
            output = vr + (round_up ? 1u : 0u);
        }

        result out;
        out.mantissa = output;
        out.exponent = e10 + removed;
        return out;
    }

private:
    static constexpr int kMantissaBits = 23;
    static constexpr int kExponentBits = 8;
    static constexpr int kBias = 127;
    static constexpr uint32_t kMaxExponent =
        (uint32_t(1) << kExponentBits) - 1u;
    static constexpr int kPow5InvBitcount = 59;
    static constexpr int kPow5Bitcount = 61;
    static constexpr int kPow5InvTableSize = 55;
    static constexpr int kPow5TableSize = 47;

    static inline uint32_t to_bits(float value)
    {
        uint32_t bits = 0;
        std::memcpy(&bits, &value, sizeof(bits));
        return bits;
    }

    static inline decimal decode(uint32_t bits)
    {
        const bool negative = ((bits >> 31) & 1u) != 0;
        const uint32_t ieee_mantissa = bits & ((1u << kMantissaBits) - 1u);
        const uint32_t ieee_exponent =
            (bits >> kMantissaBits) & kMaxExponent;

        decimal out = {0, 0, negative, decimal_kind::finite};
        if (ieee_exponent == kMaxExponent)
        {
            out.kind = ieee_mantissa == 0
                ? decimal_kind::infinity : decimal_kind::nan;
            return out;
        }
        if (ieee_exponent == 0 && ieee_mantissa == 0)
        {
            out.kind = decimal_kind::zero;
            return out;
        }
        const result r = f2d(ieee_mantissa, ieee_exponent);
        out.mantissa = r.mantissa;
        out.exponent = r.exponent;
        return out;
    }

    static inline uint32_t log10_pow2(int32_t e)
    {
        return (static_cast<uint32_t>(e) * 78913u) >> 18;
    }

    static inline uint32_t log10_pow5(int32_t e)
    {
        return (static_cast<uint32_t>(e) * 732923u) >> 20;
    }

    static inline int32_t pow5_bits(int32_t e)
    {
        return static_cast<int32_t>(
            (static_cast<uint32_t>(e) * 1217359u) >> 19) + 1;
    }

    static inline uint32_t mul_shift_32(uint32_t m, uint64_t factor,
                                        int32_t shift)
    {
        const uint32_t factor_lo = static_cast<uint32_t>(factor);
        const uint32_t factor_hi = static_cast<uint32_t>(factor >> 32);
        const uint64_t bits0 = static_cast<uint64_t>(m) * factor_lo;
        const uint64_t bits1 = static_cast<uint64_t>(m) * factor_hi;
        const uint64_t sum = (bits0 >> 32) + bits1;
        return static_cast<uint32_t>(sum >> (shift - 32));
    }

    static inline uint32_t mul_pow5_inv_div_pow2(uint32_t m, uint32_t q,
                                                 int32_t j)
    {
        return mul_shift_32(m, pow5_inv_split()[q], j);
    }

    static inline uint32_t mul_pow5_div_pow2(uint32_t m, uint32_t i,
                                             int32_t j)
    {
        return mul_shift_32(m, pow5_split()[i], j);
    }

    static inline uint32_t pow5_factor_32(uint32_t value)
    {
        uint32_t count = 0;
        if (value == 0)
        {
            return 0;
        }
        for (;;)
        {
            const uint32_t q = value / 5u;
            const uint32_t r = value % 5u;
            if (r != 0)
            {
                break;
            }
            value = q;
            ++count;
        }
        return count;
    }

    static inline bool multiple_of_pow5_32(uint32_t value, uint32_t p)
    {
        return pow5_factor_32(value) >= p;
    }

    static inline bool multiple_of_pow2_32(uint32_t value, uint32_t p)
    {
        return (value & ((1u << p) - 1u)) == 0;
    }

    static inline const uint64_t* pow5_inv_split()
    {
        static const uint64_t table[kPow5InvTableSize] = {
            576460752303423489ull, 461168601842738791ull,
            368934881474191033ull, 295147905179352826ull,
            472236648286964522ull, 377789318629571618ull,
            302231454903657294ull, 483570327845851670ull,
            386856262276681336ull, 309485009821345069ull,
            495176015714152110ull, 396140812571321688ull,
            316912650057057351ull, 507060240091291761ull,
            405648192073033409ull, 324518553658426727ull,
            519229685853482763ull, 415383748682786211ull,
            332306998946228969ull, 531691198313966350ull,
            425352958651173080ull, 340282366920938464ull,
            544451787073501542ull, 435561429658801234ull,
            348449143727040987ull, 557518629963265579ull,
            446014903970612463ull, 356811923176489971ull,
            570899077082383953ull, 456719261665907162ull,
            365375409332725730ull, 292300327466180584ull,
            467680523945888934ull, 374144419156711148ull,
            299315535325368918ull, 478904856520590269ull,
            383123885216472215ull, 306499108173177772ull,
            490398573077084435ull, 392318858461667548ull,
            313855086769334039ull, 502168138830934462ull,
            401734511064747569ull, 321387608851798056ull,
            514220174162876889ull, 411376139330301511ull,
            329100911464241209ull, 526561458342785934ull,
            421249166674228747ull, 336999333339382998ull,
            539198933343012796ull, 431359146674410237ull,
            345087317339528190ull, 552139707743245103ull,
            441711766194596083ull
        };
        return table;
    }

    static inline const uint64_t* pow5_split()
    {
        static const uint64_t table[kPow5TableSize] = {
            1152921504606846976ull, 1441151880758558720ull,
            1801439850948198400ull, 2251799813685248000ull,
            1407374883553280000ull, 1759218604441600000ull,
            2199023255552000000ull, 1374389534720000000ull,
            1717986918400000000ull, 2147483648000000000ull,
            1342177280000000000ull, 1677721600000000000ull,
            2097152000000000000ull, 1310720000000000000ull,
            1638400000000000000ull, 2048000000000000000ull,
            1280000000000000000ull, 1600000000000000000ull,
            2000000000000000000ull, 1250000000000000000ull,
            1562500000000000000ull, 1953125000000000000ull,
            1220703125000000000ull, 1525878906250000000ull,
            1907348632812500000ull, 1192092895507812500ull,
            1490116119384765625ull, 1862645149230957031ull,
            1164153218269348144ull, 1455191522836685180ull,
            1818989403545856475ull, 2273736754432320594ull,
            1421085471520200371ull, 1776356839400250464ull,
            2220446049250313080ull, 1387778780781445675ull,
            1734723475976807094ull, 2168404344971008868ull,
            1355252715606880542ull, 1694065894508600678ull,
            2117582368135750847ull, 1323488980084844279ull,
            1654361225106055349ull, 2067951531382569187ull,
            1292469707114105741ull, 1615587133892632177ull,
            2019483917365790221ull
        };
        return table;
    }
};
////////////////////////////////////////////////////////////////////////////////
} // namespace ryu_detail
} // namespace eco
