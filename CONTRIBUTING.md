# Contributing to mcu-strtab

Thank you for helping improve `sfwa/mcu-strtab`. Every pull request should include:

1. **Clear scope:** What changes, why, and how it was verified.
2. **Requirements & traceability:** Update `spec/reqs/core.toml`, `@implements`
   tags in owned sources, and `@verifies ... [normal, robustness] (TestName)`
   tags in `tests/test_mcu_strtab.cpp` for any behavioural change.
3. **100% coverage & MISRA compliance:** Maintain 100.00% region, line, branch,
   and MC/DC coverage (including per-instantiation template coverage), zero
   undeviated `clang-tidy-safety` / structural MISRA findings, zero heap, zero
   static RAM, and zero undocumented `#ifdef` directives.

## Local build and test

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DMCU_STRTAB_WARNINGS_AS_ERRORS=ON -DMCU_STRTAB_BUILD_EXAMPLES=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```

## Formatting and static checks

Format all C++ files with Google style (`.clang-format`):

```sh
git ls-files '*.hpp' '*.cpp' | xargs clang-format -i
```

Do not hand-edit `.clang-tidy`; regenerate it with `sfwa-qa sync` so
`sfwa-qa check-sync` passes in CI.
