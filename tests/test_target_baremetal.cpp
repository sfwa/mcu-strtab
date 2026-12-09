// Bare-metal Cortex-M7 QEMU target verification suite for sfwa/mcu-strtab.
// Linked with sfwa/qa's Cortex-M startup (CCR.DIV_0_TRP=1, CCR.UNALIGN_TRP=1).

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string_view>

#include "airside_test_schema.hpp"
#include "mcu_strtab/strtab.hpp"

namespace {

int g_failures = 0;

void check_target(bool cond, int line) {
  if (!cond) {
    std::printf("TARGET FAIL line %d\n", line);
    ++g_failures;
  }
}

struct SmallTargetGroup {
  static constexpr std::array<std::string_view, 5> names = {{
      "SYS_ID",
      "SYS_MODE",
      "TEMP_\xC2\xB0"
      "C",
      "\xC2\xB0"
      "DEG",
      "DEL\x7F"
      "X",
  }};
};

}  // namespace

int main() {
  // 1. Small AutoStringTable -> RawPacked + Linear
  using SmallTable = mcu_strtab::AutoStringTable<SmallTargetGroup>;
  static_assert(SmallTable::kEncoding == mcu_strtab::Encoding::RawPacked);
  static_assert(SmallTable::kLookup == mcu_strtab::Lookup::Linear);

  std::array<char, 64> buf{};
  for (uint16_t i = 0U; i < SmallTable::kCount; ++i) {
    const std::string_view expected = SmallTargetGroup::names[i];
    const size_t n = SmallTable::decode(i, buf.data(), buf.size());
    check_target(n == expected.size(), __LINE__);
    check_target(std::memcmp(buf.data(), expected.data(), n) == 0, __LINE__);
    check_target(buf[n] == '\0', __LINE__);
    check_target(SmallTable::find(expected) == i, __LINE__);
    check_target(SmallTable::equals(i, expected), __LINE__);
  }
  check_target(SmallTable::find("MISSING") == mcu_strtab::kNotFound, __LINE__);

  // 2. Realistic 220-param AutoStringTable -> ByteToken + LexBinary (u8 IDs)
  using AirsideTable = mcu_strtab::AutoStringTable<
      test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema>;
  static_assert(AirsideTable::kCount == 220U);
  static_assert(AirsideTable::kEncoding == mcu_strtab::Encoding::ByteToken);
  static_assert(AirsideTable::kLookup == mcu_strtab::Lookup::LexBinary);

  check_target(
      AirsideTable::find("SERVO8_REVERSED") ==
          static_cast<uint16_t>(
              AirsideTable::group_offset<test_schema::ServoParamSchema>() +
              48U),
      __LINE__);
  check_target(AirsideTable::find("hitl_live_out") == 219U, __LINE__);
  check_target(AirsideTable::find("NO_SUCH_PARAM") == mcu_strtab::kNotFound,
               __LINE__);

  size_t total_chars = 0U;
  for (uint16_t id = 0U; id < AirsideTable::kCount; ++id) {
    const size_t n = AirsideTable::decode(id, buf.data(), buf.size());
    check_target(n > 0U && n < buf.size(), __LINE__);
    check_target(AirsideTable::find(buf.data(), n) == id, __LINE__);
    check_target(AirsideTable::compare(id, buf.data(), n) == 0, __LINE__);
    total_chars += n;
  }
  check_target(total_chars == AirsideTable::kRawBytes, __LINE__);

  // 3. Wide 264-param table -> ByteToken + HashBinary (u16 IDs, aligned u32
  // hashes)
  using WideHashTable = mcu_strtab::CompiledStringTable<
      mcu_strtab::Encoding::ByteToken, mcu_strtab::Lookup::HashBinary,
      test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema, test_schema::NavExtraParamSchema>;
  static_assert(WideHashTable::kCount == 264U);

  check_target(WideHashTable::find("NAV_HOME_LON_E7") == 263U, __LINE__);
  check_target(WideHashTable::find("NAV_NOT_PRESENT") == mcu_strtab::kNotFound,
               __LINE__);
  const size_t nav_len = WideHashTable::decode(263U, buf.data(), buf.size());
  check_target(nav_len == 15U, __LINE__);
  check_target(std::strcmp(buf.data(), "NAV_HOME_LON_E7") == 0, __LINE__);

  // 4. Defensive out-of-range & truncation checks on Cortex-M7
  check_target(AirsideTable::decode(220U, buf.data(), buf.size()) == 0U,
               __LINE__);
  check_target(buf[0] == '\0', __LINE__);
  check_target(AirsideTable::decode(0U, buf.data(), 4U) == 9U, __LINE__);
  check_target(std::strcmp(buf.data(), "mav") == 0, __LINE__);

  std::printf(
      "mcu-strtab Cortex-M7 target tests: %s (220p rodata=%u B vs raw=%u B, "
      "tokens=%u)\n",
      (g_failures == 0) ? "PASS" : "FAIL",
      static_cast<unsigned>(AirsideTable::kRodataBytes),
      static_cast<unsigned>(AirsideTable::kRawRodataBytes),
      static_cast<unsigned>(AirsideTable::kDictTokens));
  return (g_failures == 0) ? 0 : 1;
}
