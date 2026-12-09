// Benchmark harness for sfwa/mcu-strtab compatible with sfwa/mcu-bench
// (when compiled with -DMCU_STRTAB_USE_MCU_BENCH) or standalone host timing.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <string_view>

#include "../tests/airside_test_schema.hpp"
#include "mcu_strtab/strtab.hpp"

#ifdef MCU_STRTAB_USE_MCU_BENCH
#include "mcu_bench.h"
#endif

#if defined(__GNUC__) || defined(__clang__)
#define MCU_STRTAB_BENCH_NOINLINE __attribute__((noinline))
#else
#define MCU_STRTAB_BENCH_NOINLINE
#endif

namespace {

using AirsideRawLinear = mcu_strtab::CompiledStringTable<
    mcu_strtab::Encoding::RawPacked, mcu_strtab::Lookup::Linear,
    test_schema::SysParamSchema, test_schema::SupParamSchema,
    test_schema::ActParamSchema, test_schema::ServoParamSchema,
    test_schema::CtlParamSchema, test_schema::PlnParamSchema,
    test_schema::CanParamSchema, test_schema::LogParamSchema,
    test_schema::HitlParamSchema>;

using AirsideRawLex = mcu_strtab::CompiledStringTable<
    mcu_strtab::Encoding::RawPacked, mcu_strtab::Lookup::LexBinary,
    test_schema::SysParamSchema, test_schema::SupParamSchema,
    test_schema::ActParamSchema, test_schema::ServoParamSchema,
    test_schema::CtlParamSchema, test_schema::PlnParamSchema,
    test_schema::CanParamSchema, test_schema::LogParamSchema,
    test_schema::HitlParamSchema>;

using AirsideRawHash = mcu_strtab::CompiledStringTable<
    mcu_strtab::Encoding::RawPacked, mcu_strtab::Lookup::HashBinary,
    test_schema::SysParamSchema, test_schema::SupParamSchema,
    test_schema::ActParamSchema, test_schema::ServoParamSchema,
    test_schema::CtlParamSchema, test_schema::PlnParamSchema,
    test_schema::CanParamSchema, test_schema::LogParamSchema,
    test_schema::HitlParamSchema>;

using AirsideBtLinear = mcu_strtab::CompiledStringTable<
    mcu_strtab::Encoding::ByteToken, mcu_strtab::Lookup::Linear,
    test_schema::SysParamSchema, test_schema::SupParamSchema,
    test_schema::ActParamSchema, test_schema::ServoParamSchema,
    test_schema::CtlParamSchema, test_schema::PlnParamSchema,
    test_schema::CanParamSchema, test_schema::LogParamSchema,
    test_schema::HitlParamSchema>;

using AirsideBtLex = mcu_strtab::CompiledStringTable<
    mcu_strtab::Encoding::ByteToken, mcu_strtab::Lookup::LexBinary,
    test_schema::SysParamSchema, test_schema::SupParamSchema,
    test_schema::ActParamSchema, test_schema::ServoParamSchema,
    test_schema::CtlParamSchema, test_schema::PlnParamSchema,
    test_schema::CanParamSchema, test_schema::LogParamSchema,
    test_schema::HitlParamSchema>;

using AirsideBtHash = mcu_strtab::CompiledStringTable<
    mcu_strtab::Encoding::ByteToken, mcu_strtab::Lookup::HashBinary,
    test_schema::SysParamSchema, test_schema::SupParamSchema,
    test_schema::ActParamSchema, test_schema::ServoParamSchema,
    test_schema::CtlParamSchema, test_schema::PlnParamSchema,
    test_schema::CanParamSchema, test_schema::LogParamSchema,
    test_schema::HitlParamSchema>;

// ---------------------------------------------------------------------------
// Plain `const char* const[]` baseline over the exact same 220-parameter schema
// ---------------------------------------------------------------------------

template <typename... Groups>
constexpr std::array<std::string_view, (0U + ... + Groups::names.size())>
merge_schema_views() noexcept {
  std::array<std::string_view, (0U + ... + Groups::names.size())> out{};
  size_t pos = 0U;
  auto append = [&](const auto& arr) {
    for (const std::string_view s : arr) {
      out[pos] = s;
      ++pos;
    }
  };
  (append(Groups::names), ...);
  return out;
}

constexpr auto kPlainViews =
    merge_schema_views<test_schema::SysParamSchema, test_schema::SupParamSchema,
                       test_schema::ActParamSchema,
                       test_schema::ServoParamSchema,
                       test_schema::CtlParamSchema, test_schema::PlnParamSchema,
                       test_schema::CanParamSchema, test_schema::LogParamSchema,
                       test_schema::HitlParamSchema>();

constexpr size_t kPlainCount = kPlainViews.size();

constexpr std::array<const char*, kPlainCount> build_plain_ptrs() noexcept {
  std::array<const char*, kPlainCount> ptrs{};
  for (size_t i = 0U; i < kPlainCount; ++i) {
    ptrs[i] = kPlainViews[i].data();
  }
  return ptrs;
}

constexpr size_t measure_plain_cstr_bytes() noexcept {
  size_t total = 0U;
  for (size_t i = 0U; i < kPlainCount; ++i) {
    total += kPlainViews[i].size() + 1U;
  }
  return total;
}

// Stored in .rodata as a standard NUL-terminated `const char* const[]` array.
constexpr std::array<const char*, kPlainCount> kPlainNames = build_plain_ptrs();
constexpr size_t kPlainCstrPoolBytes = measure_plain_cstr_bytes();
constexpr size_t kPlainRodataBytes32 =
    kPlainCstrPoolBytes + (kPlainCount * sizeof(uint32_t));

// Out-of-line freestanding helpers matching the exact ABI boundary and wire
// semantics (unsigned-byte compare against non-NUL-terminated wire[0..len),
// bounded NUL-terminated decode into caller buffer) of libmcu_strtab.a.
MCU_STRTAB_BENCH_NOINLINE int plain_compare(const char* s, const char* wire,
                                            size_t wire_len) noexcept {
  for (size_t i = 0U; i < wire_len; ++i) {
    const uint8_t ca = static_cast<uint8_t>(s[i]);
    if (ca == 0U) {
      return -1;
    }
    const uint8_t cb = static_cast<uint8_t>(wire[i]);
    if (ca != cb) {
      return (ca < cb) ? -1 : 1;
    }
  }
  return (s[wire_len] == '\0') ? 0 : 1;
}

MCU_STRTAB_BENCH_NOINLINE bool plain_equals(const char* const* names,
                                            uint16_t count, uint16_t id,
                                            const char* wire,
                                            size_t wire_len) noexcept {
  if ((names == nullptr) || (id >= count) ||
      ((wire == nullptr) && (wire_len > 0U))) {
    return false;
  }
  return plain_compare(names[id], wire, wire_len) == 0;
}

MCU_STRTAB_BENCH_NOINLINE uint16_t plain_find(const char* const* names,
                                              uint16_t count, const char* wire,
                                              size_t wire_len) noexcept {
  if ((names == nullptr) || ((wire == nullptr) && (wire_len > 0U))) {
    return mcu_strtab::kNotFound;
  }
  for (uint16_t i = 0U; i < count; ++i) {
    if (plain_compare(names[i], wire, wire_len) == 0) {
      return i;
    }
  }
  return mcu_strtab::kNotFound;
}

MCU_STRTAB_BENCH_NOINLINE size_t plain_decode(const char* const* names,
                                              uint16_t count, uint16_t id,
                                              char* out,
                                              size_t out_cap) noexcept {
  if ((names == nullptr) || (id >= count)) {
    if ((out != nullptr) && (out_cap > 0U)) {
      out[0] = '\0';
    }
    return 0U;
  }
  const char* const s = names[id];
  size_t n = 0U;
  while (s[n] != '\0') {
    if ((out != nullptr) && ((n + 1U) < out_cap)) {
      out[n] = s[n];
    }
    ++n;
  }
  if ((out != nullptr) && (out_cap > 0U)) {
    const size_t nul_pos = (n < out_cap) ? n : (out_cap - 1U);
    out[nul_pos] = '\0';
  }
  return n;
}

struct AirsidePlain {
  static constexpr uint16_t kCount = static_cast<uint16_t>(kPlainCount);
  static uint16_t find(const char* wire, size_t len) noexcept {
    return plain_find(kPlainNames.data(), kCount, wire, len);
  }
  static bool equals(uint16_t id, const char* wire, size_t len) noexcept {
    return plain_equals(kPlainNames.data(), kCount, id, wire, len);
  }
  static size_t decode(uint16_t id, char* out, size_t out_cap) noexcept {
    return plain_decode(kPlainNames.data(), kCount, id, out, out_cap);
  }
};

constexpr std::array<std::string_view, 8> kHitProbes = {{
    "mav_sysid",
    "fence_radius_m",
    "MOT5_MODE",
    "SERVO4_REVERSED",
    "SERVO8_SLEW",
    "CTL_ID_YAWK",
    "PLN_MAX_LOAD_G",
    "hitl_live_out",
}};

constexpr std::array<std::string_view, 8> kMissProbes = {{
    "mav_sysid_2",
    "SERVO9_MIN",
    "PLN_NO_SUCH",
    "ZZZZ_PARAM",
    "AAA_FIRST",
    "MOT9_OUT",
    "CTL_UNKNOWN",
    "baro_temp_c",
}};

volatile uint32_t g_sink = 0U;

template <typename Table>
void bench_find_hit() {
  uint32_t acc = 0U;
  for (const std::string_view s : kHitProbes) {
    acc += Table::find(s.data(), s.size());
  }
  g_sink = acc;
}

template <typename Table>
void bench_find_miss() {
  uint32_t acc = 0U;
  for (const std::string_view s : kMissProbes) {
    acc += Table::find(s.data(), s.size());
  }
  g_sink = acc;
}

template <typename Table>
void bench_compare_eq() {
  uint32_t acc = 0U;
  constexpr std::array<uint16_t, 8> kIds = {0U,   15U,  41U,  115U,
                                            135U, 159U, 194U, 219U};
  for (size_t i = 0U; i < kHitProbes.size(); ++i) {
    acc += static_cast<uint32_t>(
        Table::equals(kIds[i], kHitProbes[i].data(), kHitProbes[i].size()));
  }
  g_sink = acc;
}

template <typename Table>
void bench_decode_all() {
  std::array<char, 32> out{};
  uint32_t acc = 0U;
  for (uint16_t id = 0U; id < Table::kCount; ++id) {
    const size_t n = Table::decode(id, out.data(), out.size());
    acc += static_cast<uint32_t>(n) + static_cast<uint8_t>(out[0]);
  }
  g_sink = acc;
}

}  // namespace

#ifdef MCU_STRTAB_USE_MCU_BENCH
int main() {
  // Each region benchmarks 8 representative probes (or full 220-param decode);
  // divide reported per-iteration time by 8 for single-query latency.
  MCU_BENCH_RUN("plain_find_hit_8x", 200, bench_find_hit<AirsidePlain>());
  MCU_BENCH_RUN("raw_linear_find_hit_8x", 200,
                bench_find_hit<AirsideRawLinear>());
  MCU_BENCH_RUN("raw_lex_find_hit_8x", 200, bench_find_hit<AirsideRawLex>());
  MCU_BENCH_RUN("raw_hash_find_hit_8x", 200, bench_find_hit<AirsideRawHash>());
  MCU_BENCH_RUN("bt_linear_find_hit_8x", 200,
                bench_find_hit<AirsideBtLinear>());
  MCU_BENCH_RUN("bt_lex_find_hit_8x", 200, bench_find_hit<AirsideBtLex>());
  MCU_BENCH_RUN("bt_hash_find_hit_8x", 200, bench_find_hit<AirsideBtHash>());

  MCU_BENCH_RUN("plain_find_miss_8x", 200, bench_find_miss<AirsidePlain>());
  MCU_BENCH_RUN("raw_linear_find_miss_8x", 200,
                bench_find_miss<AirsideRawLinear>());
  MCU_BENCH_RUN("raw_lex_find_miss_8x", 200, bench_find_miss<AirsideRawLex>());
  MCU_BENCH_RUN("raw_hash_find_miss_8x", 200,
                bench_find_miss<AirsideRawHash>());
  MCU_BENCH_RUN("bt_linear_find_miss_8x", 200,
                bench_find_miss<AirsideBtLinear>());
  MCU_BENCH_RUN("bt_lex_find_miss_8x", 200, bench_find_miss<AirsideBtLex>());
  MCU_BENCH_RUN("bt_hash_find_miss_8x", 200, bench_find_miss<AirsideBtHash>());

  MCU_BENCH_RUN("plain_equals_8x", 500, bench_compare_eq<AirsidePlain>());
  MCU_BENCH_RUN("raw_equals_8x", 500, bench_compare_eq<AirsideRawLex>());
  MCU_BENCH_RUN("bt_equals_8x", 500, bench_compare_eq<AirsideBtLex>());

  MCU_BENCH_RUN("plain_decode_all_220", 100, bench_decode_all<AirsidePlain>());
  MCU_BENCH_RUN("raw_decode_all_220", 100, bench_decode_all<AirsideRawLex>());
  MCU_BENCH_RUN("bt_decode_all_220", 100, bench_decode_all<AirsideBtLex>());
  return 0;
}
#else
int main() {
  std::printf("220-param .rodata comparison (32-bit MCU pointer width):\n");
  std::printf("  Plain const char*[]    : %zu B (cstr=%zu + ptrs=%zu)\n",
              kPlainRodataBytes32, kPlainCstrPoolBytes,
              kPlainCount * sizeof(uint32_t));
  std::printf("  RawPacked + Linear     : %zu B\n",
              AirsideRawLinear::kRodataBytes);
  std::printf("  RawPacked + LexBinary  : %zu B\n",
              AirsideRawLex::kRodataBytes);
  std::printf("  RawPacked + HashBinary : %zu B\n",
              AirsideRawHash::kRodataBytes);
  std::printf("  ByteToken + Linear     : %zu B (tokens=%zu, raw_bypass=%zu)\n",
              AirsideBtLinear::kRodataBytes, AirsideBtLinear::kDictTokens,
              AirsideBtLinear::kRawBypassCount);
  std::printf("  ByteToken + LexBinary  : %zu B\n", AirsideBtLex::kRodataBytes);
  std::printf("  ByteToken + HashBinary : %zu B\n",
              AirsideBtHash::kRodataBytes);

  // Verify exact parity between plain const strings and mcu_strtab.
  bench_find_hit<AirsidePlain>();
  const uint32_t hit_plain = g_sink;
  bench_find_hit<AirsideBtLex>();
  const uint32_t hit_bt_lex = g_sink;

  bench_find_miss<AirsidePlain>();
  const uint32_t miss_plain = g_sink;
  bench_find_miss<AirsideBtLex>();
  const uint32_t miss_bt_lex = g_sink;

  bench_compare_eq<AirsidePlain>();
  const uint32_t eq_plain = g_sink;
  bench_compare_eq<AirsideBtLex>();
  const uint32_t eq_bt = g_sink;

  bench_decode_all<AirsidePlain>();
  const uint32_t dec_plain = g_sink;
  bench_decode_all<AirsideBtLex>();
  const uint32_t dec_bt = g_sink;

  const bool ok = (hit_plain == hit_bt_lex) && (miss_plain == miss_bt_lex) &&
                  (eq_plain == eq_bt) && (dec_plain == dec_bt) &&
                  (dec_bt != 0U);
  return ok ? 0 : 1;
}
#endif
