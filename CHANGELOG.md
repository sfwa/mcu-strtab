# Changelog

All notable changes to `sfwa/mcu-strtab` are documented in this file.

The format is based on [Keep a Changelog](https://keepachangelog.com/en/1.1.0/),
and this project adheres to [Semantic Versioning](https://semver.org/spec/v2.0.0.html).

## [Unreleased]

### Added

- Initial `sfwa/mcu-strtab` C++17 library (`include/mcu_strtab/{version,runtime,builder,strtab}.hpp`, `src/runtime.cpp`).
- `Encoding::RawPacked`, `Encoding::ByteToken` (leading-bit raw bypass + 127-token dictionary + `0x7F` escape for `0x7F`/UTF-8), and `Encoding::Auto` (exact compile-time total-Flash selection).
- `Lookup::Linear`, `Lookup::LexBinary` (8-bit/16-bit IDs), `Lookup::HashBinary` (FNV-1a 32-bit hashes + parallel 8-bit/16-bit IDs + equality check), and `Lookup::Auto`.
- `CompiledStringTable<Enc, Mode, Groups...>` and `AutoStringTable<Groups...>` with compile-time group merging, `group_offset<Group>()`, and `static_assert` duplicate and 32-bit FNV-1a hash collision checks.
- Full `sfwa/qa` v0.3.0 integration (100% region/line/branch/MC/DC coverage, strict `clang-tidy-safety` + MISRA C++:2023 structural checks, bare-metal Cortex-M7 embedded/resources/QEMU verification, DO-332 audit, bidirectional RTM, and DAL A scorecard).
- CMake install/export package (`mcu_strtab::mcu_strtab`), ESP-IDF component (`idf_component.yml`, `Kconfig`), PlatformIO (`library.json`), and Zephyr module (`zephyr/`).
