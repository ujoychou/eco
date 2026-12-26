# Vendored ulfjack/ryu

This directory contains a minimal copy of the reference C implementation of
Ryu, used only as an oracle for correctness and performance comparison.

- Upstream: https://github.com/ulfjack/ryu
- Commit: 4c0618b ("update CMake minimum version and let IntelLLVM build
  generic128", the HEAD used by this project)
- License: Apache-2.0 OR Boost-1.0 (see LICENSE-Apache2 / LICENSE-Boost)

Files copied under `ryu/`:

    common.h
    d2s.c
    d2s_full_table.h
    d2s_intrinsics.h
    digit_table.h
    f2s.c
    f2s_full_table.h
    f2s_intrinsics.h
    ryu.h

`d2fixed`, `generic_128`, `s2d` and `s2f` are not needed by these tests and
are intentionally omitted. The files are unmodified.

The test-side wrappers `ref_d2d.c` and `ref_f2d.c` include `d2s.c` / `f2s.c`
directly so the static `d2d()` / `f2d()` cores can be called without a
string-formatting round trip. The upstream sources are not compiled
separately, which avoids duplicate symbols.

`ryu_ref.h` declares what the wrappers export. Besides the cores, the static
helpers (`log10Pow2`, `pow5bits`, `mulShift64`, ...) and the tables
(`DOUBLE_POW5_INV_SPLIT`, `DOUBLE_POW5_SPLIT`) are exported, so a migration
error in `eco/cast/cast_double_ryu.hpp` / `cast_float_ryu.hpp` is located
directly instead of waiting for a random number to hit it.

`ref_f2d.c` defines `RYU_FLOAT_FULL_TABLE` before including `f2s.c`: it
selects the float tables of `f2s_full_table.h`. eco uses the other variant of
upstream (the high 64 bits of the double tables), the results are the same.

The tests that use this oracle are `test/unit/cast/test_ryu_migration.cpp`
(migration), `test/unit/cast/test_double_to_string.cpp` (formatting) and
`test/perf/cast/perf_cast.cpp` (performance).
