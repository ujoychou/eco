// The vendored ulfjack/ryu implementation as the oracle of the tests: the
// cores, helpers and tables of d2s.c / f2s.c that are static in upstream are
// exported by ref_d2d.c / ref_f2d.c.
#ifndef ECO_TEST_RYU_REF_H
#define ECO_TEST_RYU_REF_H

#include <stdint.h>

#ifdef __cplusplus
extern "C" {
#endif

// Shortest text of upstream (ryu/ryu.h): "1.2345E3", "-0E0", "NaN", "Infinity".
// The text isn't null-terminated, return its size.
int d2s_buffered_n(double f, char* result);
int f2s_buffered_n(float f, char* result);

// Core: a finite and non-zero value -> mantissa * 10^exponent.
int ryu_ref_d2d(uint64_t ieee_mantissa, uint32_t ieee_exponent,
                uint64_t* out_mantissa, int32_t* out_exponent);
int ryu_ref_f2d(uint32_t ieee_mantissa, uint32_t ieee_exponent,
                uint32_t* out_mantissa, int32_t* out_exponent);

// Tables: the double tables have `rows` rows of { low, high }.
const uint64_t* ryu_ref_double_pow5_inv_split(int* rows);
const uint64_t* ryu_ref_double_pow5_split(int* rows);
const uint64_t* ryu_ref_float_pow5_inv_split(int* size);
const uint64_t* ryu_ref_float_pow5_split(int* size);

// Helpers of double: e in [0, 1650] / [0, 2620] / [0, 3528], value != 0.
uint32_t ryu_ref_log10Pow2(int32_t e);
uint32_t ryu_ref_log10Pow5(int32_t e);
int32_t  ryu_ref_pow5bits(int32_t e);
uint64_t ryu_ref_mulShift64(uint64_t m, const uint64_t* mul, int32_t j);
uint32_t ryu_ref_pow5Factor(uint64_t value);
int      ryu_ref_multipleOfPowerOf5(uint64_t value, uint32_t p);
int      ryu_ref_multipleOfPowerOf2(uint64_t value, uint32_t p);

// Helpers of float: shift > 32, value != 0.
uint32_t ryu_ref_mulShift32(uint32_t m, uint64_t factor, int32_t shift);
uint32_t ryu_ref_pow5factor_32(uint32_t value);
int      ryu_ref_multipleOfPowerOf5_32(uint32_t value, uint32_t p);
int      ryu_ref_multipleOfPowerOf2_32(uint32_t value, uint32_t p);

#ifdef __cplusplus
}
#endif

#endif
