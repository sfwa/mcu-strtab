# sfwa/mcu-strtab

[![sfwa/qa](https://sfwa-qa.e76.ch/v1/sfwa/mcu-strtab/qa.svg)](https://github.com/sfwa/qa)
[![MC/DC](https://sfwa-qa.e76.ch/v1/sfwa/mcu-strtab/mcdc.svg)](https://sfwa-qa.e76.ch/sfwa/mcu-strtab)
[![Traceability](https://sfwa-qa.e76.ch/v1/sfwa/mcu-strtab/trace.svg)](https://sfwa-qa.e76.ch/sfwa/mcu-strtab)
[![RAM](https://sfwa-qa.e76.ch/v1/sfwa/mcu-strtab/ram.svg)](https://sfwa-qa.e76.ch/sfwa/mcu-strtab)
[![Stack](https://sfwa-qa.e76.ch/v1/sfwa/mcu-strtab/stack.svg)](https://sfwa-qa.e76.ch/sfwa/mcu-strtab)

Compile-time dictionary-packed C++17 string table for bare-metal microcontrollers (MAVLink / DroneCAN parameter registries, telemetry schemas, and command tables). Zero external code generators, zero dynamic allocation, zero static RAM (`.data == 0`, `.bss == 0`), zero C++ exceptions or RTTI, strict alignment safe (`CCR.UNALIGN_TRP=1`), and UTF-8 safe. MIT licence.

Subsystems declare their immutable parameter names independently in headers (`static constexpr std::array<std::string_view, K> names`), and a single translation unit merges them at compile time with `mcu_strtab::AutoStringTable<Groups...>`:

- **Automatic total-Flash encoding selection (`Encoding::Auto`):** Compares the exact compile-time `.rodata` cost of `RawPacked` vs. `ByteToken` (including the measured Cortex-M7 Thumb-2 `.text` delta of ~500 B) and emits only the smaller encoding into `.rodata` — with zero leaked raw source string literals.
- **Automatic lookup selection (`Lookup::Auto`):** Selects `Lookup::Linear` (0 B index) for small registries (`<= 24` entries) and `Lookup::LexBinary` (1 B/entry for `<= 255` entries, 2 B/entry for `> 255` entries) for larger registries, with optional `Lookup::HashBinary` (FNV-1a 32-bit hash + parallel IDs + exact equality check).
- **Compile-time safety invariants:** `static_assert` guarantees non-empty `<= 65,534` entries, max name length `<= 96`, zero duplicate names across merged groups, zero 32-bit FNV-1a hash collisions, and `uint16_t` offset bounds.
- **Shared freestanding runtime (`libmcu_strtab.a`):** All runtime `compare`, `equals`, `find`, and `decode` routines live in one compiled translation unit (`src/runtime.cpp`) with zero undefined libc/libm symbols, `0 B` static RAM, `40 B` max function stack frame, and `68 B` worst-case call-path stack depth on Cortex-M7.

## Quick start

```cpp
#include <array>
#include <string_view>

#include "mcu_strtab/strtab.hpp"

// Each subsystem declares its immutable parameter names in its own header:
struct ImuParams {
  static constexpr std::array<std::string_view, 6> names = {{
      "IMU_ACC_BIAS_X", "IMU_ACC_BIAS_Y", "IMU_ACC_BIAS_Z",
      "IMU_GYR_BIAS_X", "IMU_GYR_BIAS_Y", "IMU_GYR_BIAS_Z",
  }};
};

struct ServoParams {
  static constexpr std::array<std::string_view, 8> names = {{
      "SERVO1_MIN", "SERVO2_MIN", "SERVO3_MIN", "SERVO4_MIN",
      "SERVO1_MAX", "SERVO2_MAX", "SERVO3_MAX", "SERVO4_MAX",
  }};
};

// One translation unit merges all enabled groups at compile time:
using ParamTable = mcu_strtab::AutoStringTable<ImuParams, ServoParams>;

void handle_wire_param(const char* wire_name, size_t wire_len) {
  const uint16_t id = ParamTable::find(wire_name, wire_len);
  if (id == mcu_strtab::kNotFound) {
    return;
  }
  constexpr uint16_t kServoBase = ParamTable::group_offset<ServoParams>();
  if (id >= kServoBase) {
    const uint16_t local_idx = static_cast<uint16_t>(id - kServoBase);
    (void)local_idx;
  }

  // Zero-alloc bounded decode for parameter enumeration:
  std::array<char, 32> name_buf{};
  const size_t full_len = ParamTable::decode(id, name_buf.data(), name_buf.size());
  (void)full_len;
}
```

To force a specific encoding or lookup strategy instead of automatic selection:

```cpp
using FastHashTable = mcu_strtab::CompiledStringTable<
    mcu_strtab::Encoding::ByteToken,
    mcu_strtab::Lookup::HashBinary,
    ImuParams, ServoParams>;
```

## Integration

**CMake `FetchContent`** (or [`CPM.cmake`](https://github.com/cpm-cmake/CPM.cmake)):

```cmake
include(FetchContent)
FetchContent_Declare(
  mcu_strtab
  GIT_REPOSITORY https://github.com/sfwa/mcu-strtab.git
  GIT_TAG v1.0.0
)
FetchContent_MakeAvailable(mcu_strtab)
target_link_libraries(my_firmware PRIVATE mcu_strtab::mcu_strtab)
```

**ESP-IDF** (`idf_component.yml` and `Kconfig` included):

```sh
idf.py add-dependency "sfwa/mcu-strtab"
```

**PlatformIO** (`library.json` included):

```ini
lib_deps = sfwa/mcu-strtab
```

**Zephyr** (`zephyr/module.yml` and `zephyr/Kconfig` included — enable `CONFIG_SFWA_MCU_STRTAB=y`):

```yaml
- name: sfwa_mcu_strtab
  url: https://github.com/sfwa/mcu-strtab.git
  revision: v1.0.0
```

## How the encodings work

### `Encoding::RawPacked`
Contiguous NUL-less UTF-8/ASCII byte pool (`uint8_t data[]`) paired with `uint16_t offsets[N + 1]`. Eliminates pointer tables (4 B/entry on 32-bit ARM) and trailing NUL bytes, beating `const char*[]` at every $N \ge 1$ and beating dictionary compression in total Flash on small or low-repetition tables.

### `Encoding::ByteToken`
Byte-aligned Smaz2/BPE-style dictionary encoding mined at compile time via three `constexpr` passes (structural underscore and alpha/digit candidate extraction → greedy non-overlapping cover maximizing net Flash byte savings → exact-DP usage recount, hottest-first sorting, and non-paying pruning), followed by exact 1D dynamic programming per string:

- `begin == end`: empty string `""`
- `byte[0] < 0x80`: **raw bypass** — entire slice is stored verbatim with zero header or escape overhead (even if later bytes are `0x7F` or UTF-8 `>= 0x80`)
- `byte[0] >= 0x80`: **encoded token stream**:
  - `0x80`: optional mode prefix (emitted only when the first encoded element is a literal/escaped byte rather than a dictionary token)
  - `0x81..0xFF`: dictionary token index `0..126` (up to 127 substrings of length `2..16`)
  - `0x00..0x7E`: literal ASCII byte
  - `0x7F <raw>`: escaped literal `0x7F` or non-ASCII / UTF-8 byte (`>= 0x80`)

### `Encoding::Auto` & `Lookup::Auto`
- `Encoding::Auto` selects `Encoding::ByteToken` if and only if at least one paying dictionary token is mined and `byte_token_rodata_bytes + kDefaultByteTokenCodeOverheadBytes < raw_rodata_bytes` (where `kDefaultByteTokenCodeOverheadBytes = 500 B`, matching the measured `498 B` Thumb-2 `.text` delta on Cortex-M7 `-O2`). Otherwise it selects `Encoding::RawPacked`.
- `Lookup::Auto` selects `Lookup::Linear` for `count <= 24` and `Lookup::LexBinary` for `count > 24`.

## Cortex-M7 & Cortex-M4F benchmarks

Measured with [`sfwa/mcu-bench`](https://github.com/sfwa/mcu-bench) under QEMU TCG cycle counting (`arm-none-eabi-g++` 14.3.1 `-O2`, [`benchmarks/bench_mcu_strtab.cpp`](benchmarks/bench_mcu_strtab.cpp)) on a realistic 220-parameter flight-controller registry (`tests/airside_test_schema.hpp`, 9 subsystem groups, `2,481 B` raw string characters, `0` FP / `0` div instructions, `180 B` runtime stack HWM), compared against a plain NUL-terminated `const char* const[220]` array (`32`-bit ARM pointer width):

### Storage footprint (220 parameters)

| Configuration | `.rodata` | Dictionary tokens | Raw bypasses | Delta vs. `Plain const char*[]` |
| --- | ---: | ---: | ---: | ---: |
| `Plain const char*[]`<sup>1</sup> | `3,581 B` | — | 220 | baseline |
| `RawPacked + Linear` | `2,923 B` | 0 | 220 | `-658 B` (`-18.4%`) |
| `RawPacked + LexBinary` | `3,143 B` | 0 | 220 | `-438 B` (`-12.2%`) |
| `RawPacked + HashBinary` | `4,023 B` | 0 | 220 | `+442 B` (`+12.3%`) |
| `ByteToken + Linear` | `1,874 B` | 54 | 4 | **`-1,707 B` (`-47.7%`)** |
| **`ByteToken + LexBinary` (`AutoStringTable`)** | **`2,094 B`** | **54** | **4** | **`-1,487 B` (`-41.5%`)** |
| `ByteToken + HashBinary` | `2,974 B` | 54 | 4 | `-607 B` (`-17.0%`) |

<sup>1</sup> Unpadded `.rodata.str1.1` string pool (`2,701 B` chars+NUL) + `880 B` 4-byte pointers (measured at `-Os`). At `-O2`, ARM GCC emits 4-byte-aligned `.rodata.str1.4` (`3,006 B`), adding `+305 B` (`3,886 B` total), whereas `mcu_strtab` packs into byte-aligned `uint8_t[]` with `0 B` alignment padding at both `-Os` and `-O2`.

### Latency (220 parameters, single-query averages from 8-probe suites)

| Configuration | M7 @ 480 MHz `find` hit | M7 @ 480 MHz `find` miss | M4F @ 168 MHz `find` hit | M4F @ 168 MHz `find` miss |
| --- | ---: | ---: | ---: | ---: |
| `Plain const char*[]` | `7.58 µs` | `11.57 µs` | `32.81 µs` | `54.74 µs` |
| `RawPacked + Linear` | `12.45 µs` | `21.21 µs` | `48.73 µs` | `86.29 µs` |
| `RawPacked + LexBinary` | `1.59 µs` | `1.23 µs` | `5.10 µs` | `4.18 µs` |
| `RawPacked + HashBinary` | `0.65 µs` | `0.32 µs` | `2.39 µs` | `1.33 µs` |
| `ByteToken + Linear` | `20.72 µs` | `36.13 µs` | `83.75 µs` | `151.27 µs` |
| **`ByteToken + LexBinary` (`AutoStringTable`)** | **`2.24 µs`** | **`1.76 µs`** | **`8.33 µs`** | **`6.73 µs`** |
| `ByteToken + HashBinary` | `0.84 µs` | `0.33 µs` | `3.08 µs` | `1.33 µs` |

Single-entry `equals()` takes `0.30 µs` (`Plain const char*[]`) / `0.32 µs` (`RawPacked`) / `0.51 µs` (`ByteToken`) on Cortex-M7 @ 480 MHz (`1.10 µs` / `1.19 µs` / `1.89 µs` on M4F @ 168 MHz). Full 220-parameter bounded-copy `decode()` enumeration takes `48.1 µs` (`Plain const char*[]`, or zero-copy pointer read when no output buffer is needed) / `52.7 µs` (`RawPacked`) / `111.0 µs` (`ByteToken`) on Cortex-M7 @ 480 MHz (`170.9 µs` / `211.9 µs` / `383.2 µs` on M4F @ 168 MHz).

### Runtime archive footprint (`libmcu_strtab.a`, Cortex-M7 `-O2`)

| Metric | Measured (`arm-none-eabi-g++` 14.3.1) |
| --- | ---: |
| Static RAM (`.data` + `.bss`) | **`0 B`** |
| Undefined symbols (`arm-none-eabi-nm -u`) | **`0`** |
| `RawPacked` core (`compare` + `equals` + `decode`) | `240 B` `.text` |
| `ByteToken` core (`compare` + `equals` + `decode`) | `738 B` `.text` (`+498 B` delta) |
| Full archive (all 16 runtime functions, pre-`--gc-sections`) | `1,960 B` `.text` |
| Worst-case function stack frame (`-fstack-usage`) | **`40 B`** |
| Worst-case call-path stack depth (`-fcallgraph-info=su`) | **`68 B`** |

## Quality & Pre-Qualification (`sfwa/qa` v0.3.0)

`sfwa/mcu-strtab` integrates the [`sfwa/qa`](https://github.com/sfwa/qa) v0.3.0 verification framework targeting DO-178C / DO-332 DAL A pre-qualification evidence:

- **100.00% coverage:** 100.00% region, function, line, branch, and MC/DC coverage across all owned headers and sources (including per-instantiation template coverage).
- **MISRA C++:2023 structural & `clang-tidy-safety`:** Strict mode with **0 deviations** (`docs/misra_deviations.toml`) and **0 deactivated-code directives** (`docs/deactivated_code.toml`).
- **Bidirectional traceability:** 21 requirements (`spec/reqs/core.toml`: 6 HLR, 13 LLR, 2 CON) traced to owned sources (`@implements`) and normal + robustness tests (`@verifies`).
- **Bare-metal target verification:** Executed on Cortex-M7 QEMU (`mps2-an500`) with `CCR.DIV_0_TRP=1` and `CCR.UNALIGN_TRP=1`.
- See [`docs/safety_manual.md`](docs/safety_manual.md), [`RELEASING.md`](RELEASING.md), [`CHANGELOG.md`](CHANGELOG.md), and [`CONTRIBUTING.md`](CONTRIBUTING.md).

## Building & testing

```sh
cmake -S . -B build -DCMAKE_BUILD_TYPE=Debug -DMCU_STRTAB_WARNINGS_AS_ERRORS=ON -DMCU_STRTAB_BUILD_EXAMPLES=ON
cmake --build build --parallel
ctest --test-dir build --output-on-failure
```
