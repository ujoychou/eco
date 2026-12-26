# Third-party libraries of the tests

The libraries that eco is derived from or is compared with. They are only used
by the tests (correctness, difference and performance), eco itself doesn't
depend on them. Don't modify the files: see the README or the header comment of
each one for its version and license.

| Directory    | Upstream                                     | eco                          |
|--------------|----------------------------------------------|------------------------------|
| `fmt`        | https://github.com/fmtlib/fmt                | `eco/format`                 |
| `zmij`       | https://github.com/vitaut/zmij               | `eco/cast` (double -> text)  |
| `ryu`        | https://github.com/ulfjack/ryu               | `eco/cast` (double -> text)  |
| `ryu_64`     | https://github.com/abolz/Drachennest         | only a baseline              |
| `fast_float` | https://github.com/fastfloat/fast_float      | `eco/cast` (text -> double)  |
