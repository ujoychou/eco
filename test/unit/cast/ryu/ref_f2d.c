// Reference f2d wrapper for the vendored ulfjack/ryu implementation.
// Including f2s.c here gives access to its static f2d() core, its helpers and
// its tables, and keeps the upstream source unmodified. Do not compile f2s.c
// separately.
//
// RYU_FLOAT_FULL_TABLE selects the float tables of f2s_full_table.h: they are
// the tables that were migrated to eco/cast/cast_float_ryu.hpp. (Without it
// upstream reuses the double tables, the result of f2d is the same.)
#define RYU_FLOAT_FULL_TABLE
#include "ryu/f2s.c"
#include "ryu_ref.h"

int ryu_ref_f2d(uint32_t ieee_mantissa, uint32_t ieee_exponent,
                uint32_t* out_mantissa, int32_t* out_exponent)
{
    const floating_decimal_32 value = f2d(ieee_mantissa, ieee_exponent);
    *out_mantissa = value.mantissa;
    *out_exponent = value.exponent;
    return 0;
}

// Tables.
const uint64_t* ryu_ref_float_pow5_inv_split(int* size)
{
    *size = (int)(sizeof(FLOAT_POW5_INV_SPLIT) / sizeof(FLOAT_POW5_INV_SPLIT[0]));
    return FLOAT_POW5_INV_SPLIT;
}

const uint64_t* ryu_ref_float_pow5_split(int* size)
{
    *size = (int)(sizeof(FLOAT_POW5_SPLIT) / sizeof(FLOAT_POW5_SPLIT[0]));
    return FLOAT_POW5_SPLIT;
}

// Helpers.
uint32_t ryu_ref_mulShift32(uint32_t m, uint64_t factor, int32_t shift)
{
    return mulShift32(m, factor, shift);
}

uint32_t ryu_ref_pow5factor_32(uint32_t value)
{
    return pow5factor_32(value);
}

int ryu_ref_multipleOfPowerOf5_32(uint32_t value, uint32_t p)
{
    return multipleOfPowerOf5_32(value, p);
}

int ryu_ref_multipleOfPowerOf2_32(uint32_t value, uint32_t p)
{
    return multipleOfPowerOf2_32(value, p);
}
