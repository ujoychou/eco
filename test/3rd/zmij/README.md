# Vendored vitaut/zmij

This directory contains a minimal copy of the reference implementation of
Zmij, used only as an oracle for correctness and performance comparison.

- Upstream: https://github.com/vitaut/zmij
- Commit: 69bbda0ad4c64553b131674237eab189b2a9ca53
- License: MIT (see LICENSE)

`zmij.h` and `zmij.cc` are unmodified, the other files of upstream aren't
needed by these tests.

The tests that use this oracle are `test/unit/cast/test_zmij_migration.cpp`
(migration), `test/unit/format/test_printf.cpp` (exact precision) and
`test/perf/cast/perf_cast.cpp` (performance).
