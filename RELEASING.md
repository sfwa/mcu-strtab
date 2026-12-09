# Releases and compatibility

`mcu-strtab` follows [Semantic Versioning](https://semver.org), sharing the
same release process as [UKF](https://github.com/sfwa/ukf/blob/master/RELEASING.md),
[NMPC](https://github.com/sfwa/nmpc/blob/master/RELEASING.md), and
[mcu-geo](https://github.com/sfwa/mcu-geo/blob/master/RELEASING.md).
User-facing changes are recorded in [CHANGELOG.md](CHANGELOG.md).

## The compatibility contract

From `1.0.0`, the maintainers promise **C++17 source compatibility** within a
major version for every documented public interface listed below.

### Covered

- **Public headers:** `mcu_strtab/strtab.hpp`, `mcu_strtab/runtime.hpp`, and
  `mcu_strtab/version.hpp`.
- **Enums and constants:** `Encoding::{Auto, RawPacked, ByteToken}`,
  `Lookup::{Auto, Linear, LexBinary, HashBinary}`, `kNotFound`, `kMaxEntries`,
  `kDefaultByteTokenCodeOverheadBytes`, and `kAutoLexBinaryThreshold`.
- **Compile-time table API:** `CompiledStringTable<Enc, Mode, Groups...>` and
  `AutoStringTable<Groups...>`, their compile-time introspection constants
  (`kCount`, `kEncoding`, `kLookup`, `kRawBytes`, `kRawRodataBytes`,
  `kDictTokens`, `kDictCharBytes`, `kEncodedBytes`, `kRawBypassCount`,
  `kStorageRodataBytes`, `kIndexRodataBytes`, `kRodataBytes`, `kMaxNameLen`),
  `group_offset<Group>()`, and runtime methods `compare`, `equals`, `find`,
  and `decode`.
- **Runtime primitives:** `fnv1a_32`, `RawTableView`, `ByteTokenTableView`,
  `raw_compare`, `raw_equals`, `raw_decode`, `byte_token_compare`,
  `byte_token_equals`, `byte_token_decode`, `find_linear`,
  `find_lex_binary_u8`, `find_lex_binary_u16`, `find_hash_binary_u8`, and
  `find_hash_binary_u16`.
- **Resource guarantees:** zero heap allocation, zero static mutable RAM
  (`.data == 0`, `.bss == 0`), zero C++ exceptions/RTTI/vtables/`.init_array`,
  zero recursion, strict alignment safety (`CCR.UNALIGN_TRP=1`).
- **Build & packaging interface:** CMake target `mcu_strtab::mcu_strtab`,
  `find_package(mcu_strtab)`, CMake options (`MCU_STRTAB_BUILD_TESTS`,
  `MCU_STRTAB_BUILD_EXAMPLES`, `MCU_STRTAB_BUILD_BENCHMARKS`,
  `MCU_STRTAB_INSTALL`, `MCU_STRTAB_WARNINGS_AS_ERRORS`), ESP-IDF component,
  PlatformIO package, Zephyr module, and `MCU_STRTAB_VERSION_*` macros.

### Not covered

- Everything inside `namespace mcu_strtab::detail` and `include/mcu_strtab/builder.hpp`.
- Exact compressed `.rodata` byte counts, dictionary token choices, and cycle counts
  (these are benchmarked and checked for regressions but may improve between releases).

## Supported configurations

| | Supported |
| --- | --- |
| Language | ISO C++17 (`-fno-exceptions -fno-rtti -fno-threadsafe-statics` safe) |
| Host compilers | GCC and Clang (Debug and Release) on Linux and macOS |
| Embedded ARM | Cortex-M7 (`arm-none-eabi-g++` + QEMU `mps2-an500`, `DIV_0_TRP=1`, `UNALIGN_TRP=1`) |
| Embedded ESP32 | ESP32-S3 and ESP32-C6 with ESP-IDF v5.4+ |
| CMake | 3.16 or newer |

## Making a release

1. Update `include/mcu_strtab/version.hpp`, `library.json`, `idf_component.yml`,
   and `CITATION.cff` to the release version (e.g. `1.0.0-rc.1` or `1.0.0`).
2. Add the matching `## [X.Y.Z]` section to `CHANGELOG.md`.
3. Verify all `sfwa/qa` v0.3.0 gates pass (`embedded-qa.yml`, 100% MC/DC, 0 MISRA
   findings, Cortex-M7 embedded/resources/QEMU, DAL A scorecard) and CMake
   consumer tests pass.
4. Tag `vX.Y.Z` on `main`, push the tag, and publish the GitHub release (which
   triggers `.github/workflows/publish.yml` to upload non-prerelease versions to
   the ESP-IDF Component Registry via OIDC and to PlatformIO).
5. Bump `main` to the next `-dev` version (`X.Y.Z-dev`).
