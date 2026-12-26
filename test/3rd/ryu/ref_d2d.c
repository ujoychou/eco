// Reference d2d wrapper for the vendored ulfjack/ryu implementation.
// Including d2s.c here gives access to its static d2d() core, its helpers and
// its tables, and keeps the upstream source unmodified. Do not compile d2s.c
// separately.
#include "ryu/d2s.c"
#include "ryu_ref.h"

int ryu_ref_d2d(uint64_t ieee_mantissa, uint32_t ieee_exponent,
                uint64_t* out_mantissa, int32_t* out_exponent)
{
    const floating_decimal_64 value = d2d(ieee_mantissa, ieee_exponent);
    *out_mantissa = value.mantissa;
    *out_exponent = value.exponent;
    return 0;
}

// Tables: rows of { low, high }.
const uint64_t* ryu_ref_double_pow5_inv_split(int* rows)
{
    *rows = DOUBLE_POW5_INV_TABLE_SIZE;
    return &DOUBLE_POW5_INV_SPLIT[0][0];
}

const uint64_t* ryu_ref_double_pow5_split(int* rows)
{
    *rows = DOUBLE_POW5_TABLE_SIZE;
    return &DOUBLE_POW5_SPLIT[0][0];
}

// Helpers.
uint32_t ryu_ref_log10Pow2(int32_t e)
{
    return log10Pow2(e);
}

uint32_t ryu_ref_log10Pow5(int32_t e)
{
    return log10Pow5(e);
}

int32_t ryu_ref_pow5bits(int32_t e)
{
    return pow5bits(e);
}

uint64_t ryu_ref_mulShift64(uint64_t m, const uint64_t* mul, int32_t j)
{
    return mulShift64(m, mul, j);
}

uint32_t ryu_ref_pow5Factor(uint64_t value)
{
    return pow5Factor(value);
}

int ryu_ref_multipleOfPowerOf5(uint64_t value, uint32_t p)
{
    return multipleOfPowerOf5(value, p);
}

int ryu_ref_multipleOfPowerOf2(uint64_t value, uint32_t p)
{
    return multipleOfPowerOf2(value, p);
}
