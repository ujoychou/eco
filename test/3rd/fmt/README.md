# Vendored fmtlib/fmt

This directory contains a minimal copy of {fmt}, used only as an oracle for
correctness and performance comparison.

- Upstream: https://github.com/fmtlib/fmt
- Commit: ec3aa082b5df5b3bf57add08f065d8a74fe75bc9 (main, after 12.2)
- License: MIT with the exception of {fmt} (see LICENSE)

`base.h`, `core.h`, `format.h`, `format-inl.h`, `printf.h` and `format.cc` are
unmodified, the other files of upstream (chrono, color, compile, ranges, ...)
aren't needed by these tests.

The tests that use this library are `test/unit/format/test_fmt_migration.cpp`
(migration) and `test/perf/format/perf_format.cpp` (performance). Define
`NDEBUG` for a performance test, or else the assertions of {fmt} are measured.
