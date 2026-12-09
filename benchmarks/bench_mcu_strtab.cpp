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
  MCU_BENCH_RUN("raw_linear_find_hit_8x", 200,
                bench_find_hit<AirsideRawLinear>());
  MCU_BENCH_RUN("raw_lex_find_hit_8x", 200, bench_find_hit<AirsideRawLex>());
  MCU_BENCH_RUN("raw_hash_find_hit_8x", 200, bench_find_hit<AirsideRawHash>());
  MCU_BENCH_RUN("bt_linear_find_hit_8x", 200,
                bench_find_hit<AirsideBtLinear>());
  MCU_BENCH_RUN("bt_lex_find_hit_8x", 200, bench_find_hit<AirsideBtLex>());
  MCU_BENCH_RUN("bt_hash_find_hit_8x", 200, bench_find_hit<AirsideBtHash>());

  MCU_BENCH_RUN("raw_linear_find_miss_8x", 200,
                bench_find_miss<AirsideRawLinear>());
  MCU_BENCH_RUN("raw_lex_find_miss_8x", 200, bench_find_miss<AirsideRawLex>());
  MCU_BENCH_RUN("raw_hash_find_miss_8x", 200,
                bench_find_miss<AirsideRawHash>());
  MCU_BENCH_RUN("bt_linear_find_miss_8x", 200,
                bench_find_miss<AirsideBtLinear>());
  MCU_BENCH_RUN("bt_lex_find_miss_8x", 200, bench_find_miss<AirsideBtLex>());
  MCU_BENCH_RUN("bt_hash_find_miss_8x", 200, bench_find_miss<AirsideBtHash>());

  MCU_BENCH_RUN("raw_equals_8x", 500, bench_compare_eq<AirsideRawLex>());
  MCU_BENCH_RUN("bt_equals_8x", 500, bench_compare_eq<AirsideBtLex>());

  MCU_BENCH_RUN("raw_decode_all_220", 100, bench_decode_all<AirsideRawLex>());
  MCU_BENCH_RUN("bt_decode_all_220", 100, bench_decode_all<AirsideBtLex>());
  return 0;
}
#else
int main() {
  std::printf("220-param .rodata comparison:\n");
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
  bench_find_hit<AirsideBtLex>();
  bench_find_miss<AirsideBtLex>();
  bench_compare_eq<AirsideBtLex>();
  bench_decode_all<AirsideBtLex>();
  return (g_sink != 0U) ? 0 : 1;
}
#endif
