# sfwa/mcu-strtab — Code Coverage Baseline (Clang + MC/DC)

## Capture Metadata

- **Git commit:** `597c913`
- **Test suite:** `unit`
- **Compiler & tools:** `Ubuntu clang version 20.1.2 (0ubuntu1~24.04.3)` / `Ubuntu LLVM version 20.1.2`
- **Instrumentation flags:** `-O0 -g -fprofile-instr-generate -fcoverage-mapping -fcoverage-mcdc`
- **Counting rules:** `per-instantiation-v2` (version `2`)
- **Template coverage policy:** `per-instantiation` (every template instantiation must independently satisfy statement (region/line), decision/branch, and MC/DC coverage; compile-time-only `constexpr` functions count as uncovered unless called at runtime)
- **Primary config:** `default` — Full host test suite covering RawPacked, ByteToken, Auto encoding/lookup, compile-time + runtime builder, and all robustness boundaries
- **Machine-readable snapshot:** [`docs/coverage_baseline.json`](coverage_baseline.json)

### Reproduction

```sh
sfwa-qa coverage --no-html
sfwa-qa coverage --write-baseline
```

## Summary Table

| File | Regions | Functions | Lines | Branches | MC/DC Conditions |
| :--- | ---: | ---: | ---: | ---: | ---: |
| `include/mcu_strtab/builder.hpp` | 369 / 369 (100.00%) | 25 / 25 (100.00%) | 568 / 568 (100.00%) | 278 / 278 (100.00%) | 43 / 43 (100.00%) |
| `include/mcu_strtab/runtime.hpp` | 10 / 10 (100.00%) | 2 / 2 (100.00%) | 14 / 14 (100.00%) | 6 / 6 (100.00%) | 2 / 2 (100.00%) |
| `include/mcu_strtab/strtab.hpp` | 395 / 395 (100.00%) | 22 / 22 (100.00%) | 1187 / 1187 (100.00%) | 60 / 60 (100.00%) | 2 / 2 (100.00%) |
| `src/runtime.cpp` | 293 / 293 (100.00%) | 25 / 25 (100.00%) | 389 / 389 (100.00%) | 192 / 192 (100.00%) | 30 / 30 (100.00%) |
| **TOTAL** | **1067 / 1067 (100.00%)** | **74 / 74 (100.00%)** | **2158 / 2158 (100.00%)** | **536 / 536 (100.00%)** | **77 / 77 (100.00%)** |

## MC/DC Decision Breakdown (Per Instantiation)

Across `sfwa/mcu-strtab` there are **35** instrumented multi-condition decision instantiation(s) comprising **77** conditions (**35** fully covered, **0** partially covered, **0** at 0%):

| File | Decisions | Fully Covered | Partially Covered | 0% Covered | Conditions Covered |
| :--- | ---: | ---: | ---: | ---: | ---: |
| `include/mcu_strtab/builder.hpp` | 21 | 21 | 0 | 0 | 43 / 43 (100.00%) |
| `include/mcu_strtab/runtime.hpp` | 1 | 1 | 0 | 0 | 2 / 2 (100.00%) |
| `include/mcu_strtab/strtab.hpp` | 1 | 1 | 0 | 0 | 2 / 2 (100.00%) |
| `src/runtime.cpp` | 12 | 12 | 0 | 0 | 30 / 30 (100.00%) |
| **TOTAL** | **35** | **35** | **0** | **0** | **77 / 77 (100.00%)** |

## Uncovered MC/DC Decisions

**0** decision instantiation(s) have uncovered MC/DC independence pairs (**0** missed conditions).
