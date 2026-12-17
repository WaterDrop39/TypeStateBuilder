# TypeState Builder benchmarks

[简体中文](benchmarks.zh_CN.md) · [Project overview](../README.md)

The [baseline header](../bench/baseline/typestate_builder.hpp) supports nested groups. It stores the selected values in a tuple and computes availability through class templates. Both current strategies use the same field definitions and rules.

## What changed

- The compiler evaluates the rules for each state through `Schema::evaluate`. Its arrays exist only during constant evaluation. The evaluation shares traversal code across states and has no fixed 64-field mask.
- Inline storage uses one reusable `Cell<T>` type per field. A setter constructs its new field directly in the destination and moves existing fields. Passing a grouped selection directly to the factory removes a round of moves through a temporary tuple.
- Stable storage reserves one pool for every possible field in the chain. Only selected fields are constructed. Successful transitions transfer ownership of the pool. If constructing a new field throws, the previous state retains its pool.

## Compile cost

GCC 14.2 on Linux, C++20. The script warms up each configuration once and rotates the compile order over five sequential rounds. Times are median wall-clock milliseconds for `-O2 -c`, including code generation and excluding linking. RSS is the median of the peak resident set sizes reported by Linux `wait4`. Timings depend on machine load.

| Translation unit | Strategy | Builder classes | All classes | Compile ms | Peak RSS MiB | Object bytes |
| --- | --- | ---: | ---: | ---: | ---: | ---: |
| Eight-field counter | Baseline | 377 | 1,353 | 688.3 | 71.6 | 6,272 |
| Eight-field counter | Inline | 149 | 563 | 339.0 | 39.8 | 4,040 |
| Eight-field counter | Stable | 151 | 871 | 405.9 | 51.4 | 10,176 |
| Cuboid and conditions | Baseline | 717 | 3,627 | 1,519.8 | 153.7 | 2,320 |
| Cuboid and conditions | Inline | 321 | 1,730 | 847.1 | 105.7 | 1,168 |
| Nested groups | Baseline | 991 | 3,583 | 1,174.7 | 147.1 | 2,112 |
| Nested groups | Inline | 403 | 1,765 | 1,026.5 | 102.3 | 1,168 |

Class counts come from a separate `-fsyntax-only -fdump-lang-class` pass. The Builder column counts lines starting with `Class typestate_builder::`, including closure types. Field macros expanded in the caller's namespace only contribute to the total. The counts describe the compiler's class dump. Object size is a separate measurement, and the stable variant produced a larger object in this example.

## Copies and moves

The [counter](../bench/movement.cpp) records observable copy and move constructor calls. Eight rvalues are passed into the builder. The factory takes its arguments by value and returns a weighted checksum of 204. Pointer transfers are excluded.

| Factory | Strategy | Setter moves | Moves in build | Total moves | Copies |
| --- | --- | ---: | ---: | ---: | ---: |
| Eight separate fields | Baseline | 44 | 8 | 52 | 0 |
| Eight separate fields | Inline | 36 | 8 | 44 | 0 |
| Eight separate fields | Stable | 8 | 8 | 16 | 0 |
| One AllOf group | Baseline | 44 | 16 | 60 | 0 |
| One AllOf group | Inline | 36 | 8 | 44 | 0 |
| One AllOf group | Stable | 8 | 8 | 16 | 0 |

Passing the last field as an lvalue introduces one copy in all three versions. The separate-field move counts become 52, 43 and 15 respectively.

For this by-value factory and n rvalues, the inline strategy performs n(n−1)/2 + 2n moves. Stable storage performs 2n. A factory that retains its arguments can add moves. Compilers may eliminate much of the work for trivial fields, so move counts alone cannot predict wall time.

## Storage

The [allocation test](../bench/allocations.cpp) uses eight integers. Inline storage allocated nothing. Stable storage requested 64 bytes in one allocation and freed it once. The byte count depends on the platform, alignment and standard library. It excludes allocator overhead and any allocations made by the field values.

Stable states own their pool exclusively. Accessing an old state after pool transfer calls `std::terminate()` if the operation needs the pool. For constant evaluation, complete the chain and release the pool within one expression. Inline storage is usually preferable when there are many mutually exclusive alternatives.

## Reproduce

Run from the repository root on Linux with Python 3 and GCC.

```sh
python3 bench/measure.py 5
python3 tests/rejections.py
g++ -std=c++20 -O0 -Iinclude bench/allocations.cpp -o allocations
./allocations
g++ -std=c++20 -O2 -Iinclude tests/storage_tests.cpp -o storage_tests
./storage_tests
```

The measurement script compiles copies of the test sources in a temporary directory so that each build resolves the intended header. Compare against the recorded [compiler and move counts](../bench/results.txt) and [allocation counts](../bench/allocations.txt).
