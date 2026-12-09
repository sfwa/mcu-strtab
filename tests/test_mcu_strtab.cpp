// Host unit and robustness verification suite for sfwa/mcu-strtab.
// Supports per-test CTest dispatch (`./test_mcu_strtab <test_name>`) or running
// all tests when invoked with no arguments.

#include <array>
#include <cstddef>
#include <cstdint>
#include <cstdio>
#include <cstring>
#include <string>
#include <string_view>
#include <vector>

#include "airside_test_schema.hpp"
#include "mcu_strtab/strtab.hpp"

namespace {

int g_failures = 0;

void check_impl(bool cond, const char* expr, int line) {
  if (!cond) {
    std::fprintf(stderr, "FAIL line %d: %s\n", line, expr);
    ++g_failures;
  }
}

#define CHECK(expr) check_impl((expr), #expr, __LINE__)

template <typename Table, typename... Groups>
void verify_compiled_table(
    const std::array<std::string_view, Table::kCount>& expected) {
  std::array<char, 128> buf{};
  for (uint16_t id = 0U; id < Table::kCount; ++id) {
    const std::string_view exp = expected[id];

    // decode() full buffer
    const size_t len = Table::decode(id, buf.data(), buf.size());
    CHECK(len == exp.size());
    CHECK(std::string_view(buf.data(), len) == exp);
    CHECK(buf[len] == '\0');

    // compare() & equals() — both (const char*, size_t) and string_view
    // overloads
    CHECK(Table::compare(id, exp.data(), exp.size()) == 0);
    CHECK(Table::compare(id, exp) == 0);
    CHECK(Table::equals(id, exp.data(), exp.size()));
    CHECK(Table::equals(id, exp));

    // find() — both overloads
    CHECK(Table::find(exp.data(), exp.size()) == id);
    CHECK(Table::find(exp) == id);
  }

  // Negative probes
  CHECK(Table::find("__NO_SUCH_PARAM__", 17U) == mcu_strtab::kNotFound);
  CHECK(Table::find(std::string_view("__NO_SUCH_PARAM__")) ==
        mcu_strtab::kNotFound);
  CHECK(Table::find("0000_BEFORE_ALL") == mcu_strtab::kNotFound);
  CHECK(Table::find("zzzz_AFTER_ALL") == mcu_strtab::kNotFound);
  CHECK(Table::compare(Table::kCount, "X", 1U) == -1);
  CHECK(!Table::equals(Table::kCount, "X", 1U));
  CHECK(Table::decode(Table::kCount, buf.data(), buf.size()) == 0U);
  CHECK(buf[0] == '\0');

  // Verify runtime execution of strtab.hpp template builders matches
  // compile-time values.
  const auto rt_names = mcu_strtab::detail::concat_groups<Groups...>();
  CHECK(rt_names.size() == expected.size());
  CHECK(rt_names[0] == expected[0]);

  const auto rt_base = mcu_strtab::detail::compute_base_check<Groups...>();
  CHECK(rt_base.count == Table::kCount);
  CHECK(rt_base.no_duplicates);
  CHECK(rt_base.no_hash_collisions);

  if constexpr (Table::kRequestedEncoding != mcu_strtab::Encoding::RawPacked) {
    const auto rt_raw = mcu_strtab::detail::mine_group_dict<Groups...>();
    const auto rt_dict =
        mcu_strtab::detail::prune_group_dict<Groups...>(rt_raw);
    CHECK(rt_dict.count ==
          mcu_strtab::detail::DictCache<Groups...>::kDict.count);
  }

  const auto rt_metrics = mcu_strtab::detail::compute_table_metrics<
      Table::kRequestedEncoding, Table::kRequestedLookup, Groups...>(rt_base);
  CHECK(rt_metrics.count == Table::kCount);
  CHECK(rt_metrics.resolved_encoding == Table::kEncoding);
  CHECK(rt_metrics.resolved_lookup == Table::kLookup);
  CHECK(rt_metrics.total_rodata_bytes == Table::kRodataBytes);

  const auto rt_storage = mcu_strtab::detail::build_table_storage<
      Table::kEncoding, Table::kCount, Table::kDictTokens,
      Table::kDictCharBytes, Table::kEncodedBytes, Groups...>();
  const auto rt_view =
      mcu_strtab::detail::make_table_view<Table::kEncoding, Table::kCount,
                                          static_cast<uint16_t>(
                                              Table::kDictTokens)>(rt_storage);
  CHECK(rt_view.count == Table::kCount);

  using IdT = std::conditional_t<(Table::kCount <= 255U), uint8_t, uint16_t>;
  const auto rt_index =
      mcu_strtab::detail::build_table_index<Table::kLookup, Table::kCount, IdT,
                                            Groups...>();
  (void)rt_index;
}

// @verifies REQ-STRTAB-HLR-001 [normal, robustness] (test_fnv1a_32)
// @verifies REQ-STRTAB-LLR-001 [normal, robustness] (test_fnv1a_32)
void test_fnv1a_32() {
  // Compile-time verification of canonical FNV-1a 32-bit vectors.
  static_assert(mcu_strtab::fnv1a_32("", 0U) == 0x811c9dc5U);
  static_assert(mcu_strtab::fnv1a_32("a", 1U) == 0xe40c292cU);
  static_assert(mcu_strtab::fnv1a_32("foobar", 6U) == 0xbf9cf968U);
  static_assert(mcu_strtab::fnv1a_32(std::string_view("foobar")) ==
                0xbf9cf968U);
  static_assert(mcu_strtab::fnv1a_32(nullptr, 0U) == 0x811c9dc5U);
  static_assert(mcu_strtab::fnv1a_32(nullptr, 5U) == 0x811c9dc5U);

  // Runtime calls covering every MC/DC condition on (data == nullptr) || (len
  // == 0U).
  CHECK(mcu_strtab::fnv1a_32(nullptr, 0U) == 0x811c9dc5U);
  CHECK(mcu_strtab::fnv1a_32(nullptr, 4U) == 0x811c9dc5U);
  CHECK(mcu_strtab::fnv1a_32("abc", 0U) == 0x811c9dc5U);
  CHECK(mcu_strtab::fnv1a_32("a", 1U) == 0xe40c292cU);
  CHECK(mcu_strtab::fnv1a_32("foobar", 6U) == 0xbf9cf968U);
  CHECK(mcu_strtab::fnv1a_32(std::string_view("foobar")) == 0xbf9cf968U);

  // High-bit bytes must be promoted unsigned (independent of signed char).
  const std::array<char, 2> high = {static_cast<char>(0x80U),
                                    static_cast<char>(0xFFU)};
  const uint32_t expected_high =
      ((0x811c9dc5U ^ 0x80U) * 16777619U ^ 0xFFU) * 16777619U;
  CHECK(mcu_strtab::fnv1a_32(high.data(), high.size()) == expected_high);
}

// @verifies REQ-STRTAB-HLR-002 [normal, robustness] (test_raw_runtime)
// @verifies REQ-STRTAB-LLR-002 [normal, robustness] (test_raw_runtime)
// @verifies REQ-STRTAB-LLR-003 [normal, robustness] (test_raw_runtime)
void test_raw_runtime() {
  // Entries: 0="", 1="ALPHA", 2="BETA", 3="\xC2\xB0C"
  const std::array<uint8_t, 12> data = {
      'A', 'L', 'P', 'H', 'A', 'B', 'E', 'T', 'A', 0xC2U, 0xB0U, 'C',
  };
  const std::array<uint16_t, 5> offsets = {0U, 0U, 5U, 9U, 12U};
  const mcu_strtab::RawTableView view{data.data(), offsets.data(), 4U};

  // Normal compare & equals: <, ==, >, prefix shorter/longer, UTF-8 unsigned
  // order.
  CHECK(mcu_strtab::raw_compare(view, 0U, "", 0U) == 0);
  CHECK(mcu_strtab::raw_compare(view, 0U, "A", 1U) == -1);
  CHECK(mcu_strtab::raw_compare(view, 1U, "ALPHA", 5U) == 0);
  CHECK(mcu_strtab::raw_equals(view, 1U, "ALPHA", 5U));
  CHECK(!mcu_strtab::raw_equals(view, 1U, "ALPHB", 5U));
  CHECK(mcu_strtab::raw_compare(view, 1U, "ALPHB", 5U) == -1);
  CHECK(mcu_strtab::raw_compare(view, 1U, "ALPH@", 5U) == 1);
  CHECK(mcu_strtab::raw_compare(view, 1U, "ALPH", 4U) == 1);
  CHECK(mcu_strtab::raw_compare(view, 1U, "ALPHAA", 6U) == -1);
  // High-bit 0xC2 must compare > ASCII 'Z' (0x5A).
  CHECK(mcu_strtab::raw_compare(view, 3U, "Z", 1U) == 1);
  CHECK(mcu_strtab::raw_compare(view, 3U,
                                "\xC2\xB0"
                                "C",
                                3U) == 0);

  // Normal decode: empty, exact-fit, generous buffer.
  std::array<char, 16> out{};
  CHECK(mcu_strtab::raw_decode(view, 0U, out.data(), out.size()) == 0U);
  CHECK(out[0] == '\0');
  CHECK(mcu_strtab::raw_decode(view, 1U, out.data(), 6U) == 5U);
  CHECK(std::strcmp(out.data(), "ALPHA") == 0);
  CHECK(mcu_strtab::raw_decode(view, 3U, out.data(), out.size()) == 3U);
  CHECK(static_cast<uint8_t>(out[0]) == 0xC2U);
  CHECK(static_cast<uint8_t>(out[1]) == 0xB0U);
  CHECK(out[2] == 'C');
  CHECK(out[3] == '\0');

  // Robustness: truncation, out_cap=1, out_cap=0, out=nullptr.
  out.fill('X');
  CHECK(mcu_strtab::raw_decode(view, 1U, out.data(), 4U) == 5U);
  CHECK(std::strcmp(out.data(), "ALP") == 0);
  CHECK(out[4] == 'X');
  out.fill('X');
  CHECK(mcu_strtab::raw_decode(view, 1U, out.data(), 1U) == 5U);
  CHECK(out[0] == '\0');
  CHECK(out[1] == 'X');
  out.fill('X');
  CHECK(mcu_strtab::raw_decode(view, 1U, out.data(), 0U) == 5U);
  CHECK(out[0] == 'X');
  CHECK(mcu_strtab::raw_decode(view, 1U, nullptr, 10U) == 5U);
  CHECK(mcu_strtab::raw_decode(view, 1U, nullptr, 0U) == 5U);

  // Robustness: nullptr wire, null view fields, out-of-range id, inverted
  // offsets.
  CHECK(mcu_strtab::raw_compare(view, 0U, nullptr, 0U) == 0);
  CHECK(mcu_strtab::raw_compare(view, 1U, nullptr, 5U) == 1);
  CHECK(mcu_strtab::raw_compare(
            mcu_strtab::RawTableView{nullptr, offsets.data(), 4U}, 0U, "",
            0U) == -1);
  CHECK(mcu_strtab::raw_compare(
            mcu_strtab::RawTableView{data.data(), nullptr, 4U}, 0U, "", 0U) ==
        -1);
  CHECK(mcu_strtab::raw_compare(view, 4U, "", 0U) == -1);

  out.fill('Z');
  CHECK(mcu_strtab::raw_decode(
            mcu_strtab::RawTableView{nullptr, offsets.data(), 4U}, 0U,
            out.data(), out.size()) == 0U);
  CHECK(out[0] == '\0');
  out.fill('Z');
  CHECK(
      mcu_strtab::raw_decode(mcu_strtab::RawTableView{data.data(), nullptr, 4U},
                             0U, out.data(), out.size()) == 0U);
  CHECK(out[0] == '\0');
  out.fill('Z');
  CHECK(mcu_strtab::raw_decode(view, 4U, out.data(), out.size()) == 0U);
  CHECK(out[0] == '\0');

  const std::array<uint16_t, 2> bad_offsets = {5U, 2U};
  const mcu_strtab::RawTableView bad_view{data.data(), bad_offsets.data(), 1U};
  CHECK(mcu_strtab::raw_compare(bad_view, 0U, "A", 1U) == -1);
  out.fill('Z');
  CHECK(mcu_strtab::raw_decode(bad_view, 0U, out.data(), out.size()) == 0U);
  CHECK(out[0] == '\0');
}

// @verifies REQ-STRTAB-HLR-003 [normal, robustness] (test_byte_token_rt)
// @verifies REQ-STRTAB-LLR-004 [normal, robustness] (test_byte_token_rt)
// @verifies REQ-STRTAB-LLR-005 [normal, robustness] (test_byte_token_rt)
void test_byte_token_rt() {
  // Dictionary: tok 0 = "SERVO", tok 1 = "_MAX"
  const std::array<uint8_t, 9> dict_chars = {
      'S', 'E', 'R', 'V', 'O', '_', 'M', 'A', 'X',
  };
  const std::array<uint16_t, 3> dict_offsets = {0U, 5U, 9U};

  // Encoded entries:
  //   0: "" (empty: 0..0)
  //   1: "RAW_OK" (raw bypass: byte[0] < 0x80)
  //   2: "SERVO1_MAX" -> [0x81, '1', 0x82]
  //   3: "\xC2\xB0\x7F" "SERVO" -> [0x80, 0x7F, 0xC2, 0x7F, 0xB0, 0x7F, 0x7F,
  //   0x81] 4: "X_MAX" -> [0x80, 'X', 0x82]
  const std::array<uint8_t, 20> str_data = {
      'R',   'A',   'W',   '_',   'O',   'K',                  // 0..6
      0x81U, '1',   0x82U,                                     // 6..9
      0x80U, 0x7FU, 0xC2U, 0x7FU, 0xB0U, 0x7FU, 0x7FU, 0x81U,  // 9..17
      0x80U, 'X',   0x82U,                                     // 17..20
  };
  const std::array<uint16_t, 6> str_offsets = {0U, 0U, 6U, 9U, 17U, 20U};
  const mcu_strtab::ByteTokenTableView view{
      dict_chars.data(),
      dict_offsets.data(),
      str_data.data(),
      str_offsets.data(),
      2U,
      5U,
  };

  // Normal compare / equals across empty, raw bypass, token-first, mode-prefix
  // + escape.
  CHECK(mcu_strtab::byte_token_compare(view, 0U, "", 0U) == 0);
  CHECK(mcu_strtab::byte_token_compare(view, 0U, "A", 1U) == -1);
  CHECK(mcu_strtab::byte_token_equals(view, 1U, "RAW_OK", 6U));
  CHECK(mcu_strtab::byte_token_compare(view, 1U, "RAW_OJ", 6U) == 1);
  CHECK(mcu_strtab::byte_token_compare(view, 2U, "SERVO1_MAX", 10U) == 0);
  CHECK(mcu_strtab::byte_token_equals(view, 2U, "SERVO1_MAX", 10U));
  CHECK(!mcu_strtab::byte_token_equals(view, 2U, "SERVO2_MAX", 10U));
  CHECK(mcu_strtab::byte_token_compare(view, 2U, "SERVN", 5U) == 1);
  CHECK(mcu_strtab::byte_token_compare(view, 2U, "SERVP", 5U) == -1);
  CHECK(mcu_strtab::byte_token_compare(view, 2U, "SERV", 4U) == 1);
  CHECK(mcu_strtab::byte_token_compare(view, 2U, "SERVO1_MAX!", 11U) == -1);
  CHECK(mcu_strtab::byte_token_compare(view, 2U, "SERVO0_MAX", 10U) == 1);
  CHECK(mcu_strtab::byte_token_compare(view, 2U, "SERVO2_MAX", 10U) == -1);
  CHECK(mcu_strtab::byte_token_compare(view, 3U,
                                       "\xC2\xB0\x7F"
                                       "SERVO",
                                       8U) == 0);
  CHECK(mcu_strtab::byte_token_compare(view, 4U, "X_MAX", 5U) == 0);
  CHECK(mcu_strtab::byte_token_compare(view, 4U, "W_MAX", 5U) == 1);
  CHECK(mcu_strtab::byte_token_compare(view, 4U, "Y_MAX", 5U) == -1);

  // Normal decode & truncation across all stream types.
  std::array<char, 32> out{};
  CHECK(mcu_strtab::byte_token_decode(view, 0U, out.data(), out.size()) == 0U);
  CHECK(out[0] == '\0');
  CHECK(mcu_strtab::byte_token_decode(view, 1U, out.data(), out.size()) == 6U);
  CHECK(std::strcmp(out.data(), "RAW_OK") == 0);
  CHECK(mcu_strtab::byte_token_decode(view, 2U, out.data(), out.size()) == 10U);
  CHECK(std::strcmp(out.data(), "SERVO1_MAX") == 0);
  CHECK(mcu_strtab::byte_token_decode(view, 2U, out.data(), 4U) == 10U);
  CHECK(std::strcmp(out.data(), "SER") == 0);
  CHECK(mcu_strtab::byte_token_decode(view, 3U, out.data(), out.size()) == 8U);
  CHECK(std::memcmp(out.data(),
                    "\xC2\xB0\x7F"
                    "SERVO",
                    8U) == 0);
  CHECK(out[8] == '\0');
  CHECK(mcu_strtab::byte_token_decode(view, 4U, out.data(), out.size()) == 5U);
  CHECK(std::strcmp(out.data(), "X_MAX") == 0);
  CHECK(mcu_strtab::byte_token_decode(view, 2U, nullptr, 0U) == 10U);

  // Robustness: nullptr wire, null str_data/str_offsets, id >= count, inverted
  // str offsets.
  CHECK(mcu_strtab::byte_token_compare(view, 0U, nullptr, 0U) == 0);
  CHECK(mcu_strtab::byte_token_compare(view, 2U, nullptr, 3U) == 1);
  CHECK(
      mcu_strtab::byte_token_compare(
          mcu_strtab::ByteTokenTableView{dict_chars.data(), dict_offsets.data(),
                                         nullptr, str_offsets.data(), 2U, 5U},
          0U, "", 0U) == -1);
  CHECK(
      mcu_strtab::byte_token_compare(
          mcu_strtab::ByteTokenTableView{dict_chars.data(), dict_offsets.data(),
                                         str_data.data(), nullptr, 2U, 5U},
          0U, "", 0U) == -1);
  CHECK(mcu_strtab::byte_token_compare(view, 5U, "", 0U) == -1);

  CHECK(
      mcu_strtab::byte_token_decode(
          mcu_strtab::ByteTokenTableView{dict_chars.data(), dict_offsets.data(),
                                         nullptr, str_offsets.data(), 2U, 5U},
          0U, out.data(), out.size()) == 0U);
  CHECK(
      mcu_strtab::byte_token_decode(
          mcu_strtab::ByteTokenTableView{dict_chars.data(), dict_offsets.data(),
                                         str_data.data(), nullptr, 2U, 5U},
          0U, out.data(), out.size()) == 0U);
  CHECK(mcu_strtab::byte_token_decode(view, 5U, out.data(), out.size()) == 0U);

  const std::array<uint16_t, 2> inv_str_off = {6U, 2U};
  const mcu_strtab::ByteTokenTableView inv_str_view{dict_chars.data(),
                                                    dict_offsets.data(),
                                                    str_data.data(),
                                                    inv_str_off.data(),
                                                    2U,
                                                    1U};
  CHECK(mcu_strtab::byte_token_compare(inv_str_view, 0U, "", 0U) == -1);
  CHECK(mcu_strtab::byte_token_decode(inv_str_view, 0U, out.data(),
                                      out.size()) == 0U);

  // Robustness: token encountered with null dict_chars, null dict_offsets, tok
  // >= dict_count, db > de.
  CHECK(mcu_strtab::byte_token_compare(
            mcu_strtab::ByteTokenTableView{nullptr, dict_offsets.data(),
                                           str_data.data(), str_offsets.data(),
                                           2U, 5U},
            2U, "SERVO1_MAX", 10U) == -1);
  CHECK(mcu_strtab::byte_token_compare(
            mcu_strtab::ByteTokenTableView{dict_chars.data(), nullptr,
                                           str_data.data(), str_offsets.data(),
                                           2U, 5U},
            2U, "SERVO1_MAX", 10U) == -1);
  CHECK(mcu_strtab::byte_token_compare(
            mcu_strtab::ByteTokenTableView{dict_chars.data(),
                                           dict_offsets.data(), str_data.data(),
                                           str_offsets.data(), 1U, 5U},
            2U, "SERVO1_MAX", 10U) == -1);

  CHECK(mcu_strtab::byte_token_decode(
            mcu_strtab::ByteTokenTableView{nullptr, dict_offsets.data(),
                                           str_data.data(), str_offsets.data(),
                                           2U, 5U},
            2U, out.data(), out.size()) == 0U);
  CHECK(mcu_strtab::byte_token_decode(
            mcu_strtab::ByteTokenTableView{dict_chars.data(), nullptr,
                                           str_data.data(), str_offsets.data(),
                                           2U, 5U},
            2U, out.data(), out.size()) == 0U);
  CHECK(mcu_strtab::byte_token_decode(
            mcu_strtab::ByteTokenTableView{dict_chars.data(),
                                           dict_offsets.data(), str_data.data(),
                                           str_offsets.data(), 1U, 5U},
            2U, out.data(), out.size()) == 0U);

  const std::array<uint16_t, 3> inv_dict_off = {5U, 2U, 9U};
  const mcu_strtab::ByteTokenTableView inv_dict_view{dict_chars.data(),
                                                     inv_dict_off.data(),
                                                     str_data.data(),
                                                     str_offsets.data(),
                                                     2U,
                                                     5U};
  CHECK(mcu_strtab::byte_token_compare(inv_dict_view, 2U, "SERVO1_MAX", 10U) ==
        -1);
  CHECK(mcu_strtab::byte_token_decode(inv_dict_view, 2U, out.data(),
                                      out.size()) == 0U);

  // Robustness: truncated escape sequence (0x80 followed by trailing 0x7F).
  const std::array<uint8_t, 2> trunc_esc = {0x80U, 0x7FU};
  const std::array<uint16_t, 2> trunc_off = {0U, 2U};
  const mcu_strtab::ByteTokenTableView trunc_view{dict_chars.data(),
                                                  dict_offsets.data(),
                                                  trunc_esc.data(),
                                                  trunc_off.data(),
                                                  2U,
                                                  1U};
  CHECK(mcu_strtab::byte_token_compare(trunc_view, 0U, "A", 1U) == -1);
  CHECK(mcu_strtab::byte_token_decode(trunc_view, 0U, out.data(), out.size()) ==
        0U);
}

// @verifies REQ-STRTAB-HLR-004 [normal, robustness] (test_lookup_modes)
// @verifies REQ-STRTAB-LLR-006 [normal, robustness] (test_lookup_modes)
// @verifies REQ-STRTAB-LLR-007 [normal, robustness] (test_lookup_modes)
// @verifies REQ-STRTAB-LLR-008 [normal, robustness] (test_lookup_modes)
void test_lookup_modes() {
  // Small 3-entry dataset tested across both RawTableView and
  // ByteTokenTableView, with both u8 and u16 sorted ID arrays.
  const std::array<std::string_view, 3> names = {"CHARLIE", "ALPHA", "BRAVO"};
  std::array<uint8_t, 32> raw_data{};
  std::array<uint16_t, 4> raw_offsets{};
  mcu_strtab::detail::pack_raw_into(names.data(), 3U, raw_data.data(),
                                    raw_offsets.data());
  const mcu_strtab::RawTableView rview{raw_data.data(), raw_offsets.data(), 3U};

  const mcu_strtab::detail::ScratchDict dict =
      mcu_strtab::detail::build_dictionary(names.data(), 3U);
  std::array<uint8_t, 16> dict_chars{};
  std::array<uint16_t, 16> dict_offsets{};
  std::array<uint8_t, 32> bt_data{};
  std::array<uint16_t, 4> bt_offsets{};
  mcu_strtab::detail::pack_byte_token_into(
      names.data(), 3U, dict, dict_chars.data(), dict_offsets.data(),
      bt_data.data(), bt_offsets.data());
  const mcu_strtab::ByteTokenTableView bview{dict_chars.data(),
                                             dict_offsets.data(),
                                             bt_data.data(),
                                             bt_offsets.data(),
                                             static_cast<uint16_t>(dict.count),
                                             3U};

  // Lex order: ALPHA (1), BRAVO (2), CHARLIE (0)
  const std::array<uint8_t, 3> lex_u8 = {1U, 2U, 0U};
  const std::array<uint16_t, 3> lex_u16 = {1U, 2U, 0U};

  // Hash order
  std::array<mcu_strtab::detail::HashEntry, 3> sorted_h{};
  mcu_strtab::detail::build_sorted_hashes_into(names.data(), 3U,
                                               sorted_h.data());
  std::array<uint32_t, 3> hashes{};
  std::array<uint8_t, 3> hids_u8{};
  std::array<uint16_t, 3> hids_u16{};
  for (size_t i = 0U; i < 3U; ++i) {
    hashes[i] = sorted_h[i].hash;
    hids_u8[i] = static_cast<uint8_t>(sorted_h[i].id);
    hids_u16[i] = sorted_h[i].id;
  }

  for (uint16_t i = 0U; i < 3U; ++i) {
    const std::string_view s = names[i];
    CHECK(mcu_strtab::find_linear(rview, s.data(), s.size()) == i);
    CHECK(mcu_strtab::find_linear(bview, s.data(), s.size()) == i);
    CHECK(mcu_strtab::find_lex_binary_u8(rview, lex_u8.data(), s.data(),
                                         s.size()) == i);
    CHECK(mcu_strtab::find_lex_binary_u16(rview, lex_u16.data(), s.data(),
                                          s.size()) == i);
    CHECK(mcu_strtab::find_lex_binary_u8(bview, lex_u8.data(), s.data(),
                                         s.size()) == i);
    CHECK(mcu_strtab::find_lex_binary_u16(bview, lex_u16.data(), s.data(),
                                          s.size()) == i);
    CHECK(mcu_strtab::find_hash_binary_u8(rview, hashes.data(), hids_u8.data(),
                                          s.data(), s.size()) == i);
    CHECK(mcu_strtab::find_hash_binary_u16(
              rview, hashes.data(), hids_u16.data(), s.data(), s.size()) == i);
    CHECK(mcu_strtab::find_hash_binary_u8(bview, hashes.data(), hids_u8.data(),
                                          s.data(), s.size()) == i);
    CHECK(mcu_strtab::find_hash_binary_u16(
              bview, hashes.data(), hids_u16.data(), s.data(), s.size()) == i);
  }

  // Misses across all ranges (below min, middle, above max).
  for (std::string_view miss : {"000", "ALPHB", "DELTA"}) {
    CHECK(mcu_strtab::find_linear(rview, miss.data(), miss.size()) ==
          mcu_strtab::kNotFound);
    CHECK(mcu_strtab::find_linear(bview, miss.data(), miss.size()) ==
          mcu_strtab::kNotFound);
    CHECK(mcu_strtab::find_lex_binary_u8(rview, lex_u8.data(), miss.data(),
                                         miss.size()) == mcu_strtab::kNotFound);
    CHECK(mcu_strtab::find_lex_binary_u16(rview, lex_u16.data(), miss.data(),
                                          miss.size()) ==
          mcu_strtab::kNotFound);
    CHECK(mcu_strtab::find_lex_binary_u8(bview, lex_u8.data(), miss.data(),
                                         miss.size()) == mcu_strtab::kNotFound);
    CHECK(mcu_strtab::find_lex_binary_u16(bview, lex_u16.data(), miss.data(),
                                          miss.size()) ==
          mcu_strtab::kNotFound);
    CHECK(mcu_strtab::find_hash_binary_u8(rview, hashes.data(), hids_u8.data(),
                                          miss.data(), miss.size()) ==
          mcu_strtab::kNotFound);
    CHECK(mcu_strtab::find_hash_binary_u16(
              rview, hashes.data(), hids_u16.data(), miss.data(),
              miss.size()) == mcu_strtab::kNotFound);
    CHECK(mcu_strtab::find_hash_binary_u8(bview, hashes.data(), hids_u8.data(),
                                          miss.data(), miss.size()) ==
          mcu_strtab::kNotFound);
    CHECK(mcu_strtab::find_hash_binary_u16(
              bview, hashes.data(), hids_u16.data(), miss.data(),
              miss.size()) == mcu_strtab::kNotFound);
  }

  // Robustness: null index pointers -> kNotFound.
  CHECK(mcu_strtab::find_lex_binary_u8(rview, nullptr, "ALPHA", 5U) ==
        mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_lex_binary_u16(rview, nullptr, "ALPHA", 5U) ==
        mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_lex_binary_u8(bview, nullptr, "ALPHA", 5U) ==
        mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_lex_binary_u16(bview, nullptr, "ALPHA", 5U) ==
        mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_hash_binary_u8(rview, nullptr, hids_u8.data(), "ALPHA",
                                        5U) == mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_hash_binary_u8(rview, hashes.data(), nullptr, "ALPHA",
                                        5U) == mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_hash_binary_u16(rview, nullptr, hids_u16.data(),
                                         "ALPHA", 5U) == mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_hash_binary_u16(rview, hashes.data(), nullptr, "ALPHA",
                                         5U) == mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_hash_binary_u8(bview, nullptr, hids_u8.data(), "ALPHA",
                                        5U) == mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_hash_binary_u8(bview, hashes.data(), nullptr, "ALPHA",
                                        5U) == mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_hash_binary_u16(bview, nullptr, hids_u16.data(),
                                         "ALPHA", 5U) == mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_hash_binary_u16(bview, hashes.data(), nullptr, "ALPHA",
                                         5U) == mcu_strtab::kNotFound);

  // Robustness: hash hit with string mismatch (simulating a 32-bit FNV-1a
  // collision from an unregistered wire string) must be rejected by equals()
  // verification.
  const uint32_t spoof_hash = mcu_strtab::fnv1a_32("SPOOF", 5U);
  const std::array<uint32_t, 1> col_hashes = {spoof_hash};
  const std::array<uint8_t, 1> col_u8 = {0U};
  const std::array<uint16_t, 1> col_u16 = {0U};
  const mcu_strtab::RawTableView r1{raw_data.data(), raw_offsets.data(), 1U};
  const mcu_strtab::ByteTokenTableView b1{dict_chars.data(),
                                          dict_offsets.data(),
                                          bt_data.data(),
                                          bt_offsets.data(),
                                          static_cast<uint16_t>(dict.count),
                                          1U};
  CHECK(mcu_strtab::find_hash_binary_u8(r1, col_hashes.data(), col_u8.data(),
                                        "SPOOF", 5U) == mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_hash_binary_u16(r1, col_hashes.data(), col_u16.data(),
                                         "SPOOF", 5U) == mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_hash_binary_u8(b1, col_hashes.data(), col_u8.data(),
                                        "SPOOF", 5U) == mcu_strtab::kNotFound);
  CHECK(mcu_strtab::find_hash_binary_u16(b1, col_hashes.data(), col_u16.data(),
                                         "SPOOF", 5U) == mcu_strtab::kNotFound);
}

// @verifies REQ-STRTAB-HLR-005 [normal, robustness] (test_builder_core)
// @verifies REQ-STRTAB-LLR-009 [normal, robustness] (test_builder_core)
// @verifies REQ-STRTAB-LLR-011 [normal, robustness] (test_builder_core)
void test_builder_core() {
  namespace d = mcu_strtab::detail;

  // is_ascii_alpha & is_ascii_digit boundary checks (all MC/DC combinations).
  CHECK(!d::is_ascii_alpha('@'));
  CHECK(d::is_ascii_alpha('A'));
  CHECK(d::is_ascii_alpha('Z'));
  CHECK(!d::is_ascii_alpha('['));
  CHECK(!d::is_ascii_alpha('`'));
  CHECK(d::is_ascii_alpha('a'));
  CHECK(d::is_ascii_alpha('z'));
  CHECK(!d::is_ascii_alpha('{'));

  CHECK(!d::is_ascii_digit('/'));
  CHECK(d::is_ascii_digit('0'));
  CHECK(d::is_ascii_digit('9'));
  CHECK(!d::is_ascii_digit(':'));

  // cmp_sv unsigned comparisons and length tie-breaking.
  CHECK(d::cmp_sv("ABC", "ABC") == 0);
  CHECK(d::cmp_sv("ABA", "ABB") == -1);
  CHECK(d::cmp_sv("ABB", "ABA") == 1);
  CHECK(d::cmp_sv("AB", "ABC") == -1);
  CHECK(d::cmp_sv("ABC", "AB") == 1);
  CHECK(d::cmp_sv("\x7F", "\x80") == -1);
  CHECK(d::cmp_sv("\x80", "\x7F") == 1);

  // literal_encoded_bytes boundary checks.
  CHECK(d::literal_encoded_bytes(0x00U) == 1U);
  CHECK(d::literal_encoded_bytes(0x7EU) == 1U);
  CHECK(d::literal_encoded_bytes(0x7FU) == 2U);
  CHECK(d::literal_encoded_bytes(0x80U) == 2U);
  CHECK(d::literal_encoded_bytes(0xFFU) == 2U);

  // max_string_len, lex order, duplicate detection, hash collision detection.
  const std::array<std::string_view, 4> dup_names = {"B", "AA", "B", "C"};
  CHECK(d::max_string_len(dup_names.data(), 4U) == 2U);
  std::array<uint16_t, 4> lex_ids{};
  d::build_lex_order_into(dup_names.data(), 4U, lex_ids.data());
  CHECK(!d::has_no_duplicates(dup_names.data(), lex_ids.data(), 4U));

  std::array<d::HashEntry, 4> hash_entries{};
  d::build_sorted_hashes_into(dup_names.data(), 4U, hash_entries.data());
  CHECK(!d::has_no_hash_collisions(hash_entries.data(), 4U));

  const std::array<std::string_view, 3> uniq_names = {"C", "A", "BB"};
  std::array<uint16_t, 3> uniq_lex{};
  d::build_lex_order_into(uniq_names.data(), 3U, uniq_lex.data());
  CHECK(d::has_no_duplicates(uniq_names.data(), uniq_lex.data(), 3U));
  std::array<d::HashEntry, 3> uniq_h{};
  d::build_sorted_hashes_into(uniq_names.data(), 3U, uniq_h.data());
  CHECK(d::has_no_hash_collisions(uniq_h.data(), 3U));

  // Crafted ScratchDict covering:
  //   - token starting with >= 0x80 (ignored by rebuild_first_index)
  //   - two tokens sharing same first byte ('S': "SERVO", "SE") to test
  //     shorter-vs-longer DP choice (tc < best_c false & true), mismatch on
  //     k>=1, and token longer than remaining string (i + tlen > n).
  d::ScratchDict dict{};
  dict.count = 3U;
  dict.entries[0].chars = {'S', 'E', 'R', 'V', 'O'};
  dict.entries[0].len = 5U;
  dict.entries[1].chars = {'S', 'E'};
  dict.entries[1].len = 2U;
  dict.entries[2].chars = {static_cast<char>(0x80U), 'X'};
  dict.entries[2].len = 2U;
  d::rebuild_first_index(dict);
  CHECK(dict.head_by_first[static_cast<uint8_t>('S')] == 0);

  // Empty string -> raw bypass, 0 bytes.
  const d::DpResult dp_empty = d::dp_encode_one("", dict);
  CHECK(dp_empty.use_raw);
  CHECK(dp_empty.encoded_bytes == 0U);

  // Over-length string (> kMaxStrLen = 96) -> safe raw fallback.
  const std::string overlong(100U, 'A');
  const d::DpResult dp_over = d::dp_encode_one(overlong, dict);
  CHECK(dp_over.use_raw);
  CHECK(dp_over.encoded_bytes == 100U);

  // Short string "S" -> token "SE" has i + tlen > n, raw bypass wins.
  const d::DpResult dp_short = d::dp_encode_one("S", dict);
  CHECK(dp_short.use_raw);
  CHECK(dp_short.encoded_bytes == 1U);

  // "SX" -> token "SE" mismatches at k=1, raw bypass wins.
  const d::DpResult dp_mismatch = d::dp_encode_one("SX", dict);
  CHECK(dp_mismatch.use_raw);
  CHECK(dp_mismatch.encoded_bytes == 2U);

  // "SERVO" -> matches BOTH "SERVO" (cost 1) and "SE" (cost 4), so DP evaluates
  // both tc < best_c (true for "SERVO") and tc < best_c (false for "SE")!
  const d::DpResult dp_tok = d::dp_encode_one("SERVO", dict);
  CHECK(!dp_tok.use_raw);
  CHECK(dp_tok.encoded_bytes == 1U);
  CHECK(dp_tok.step_tok[0] == 0);

  // "XSERVO" -> starts with literal 'X' (needs 0x80 prefix) + token "SERVO" = 3
  // B < 6 B raw.
  const d::DpResult dp_lit_first = d::dp_encode_one("XSERVO", dict);
  CHECK(!dp_lit_first.use_raw);
  CHECK(dp_lit_first.encoded_bytes == 3U);
  CHECK(dp_lit_first.step_tok[0] == -1);
  CHECK(dp_lit_first.step_tok[1] == 0);

  // UTF-8 leading byte >= 0x80 + 0x7F + "SERVO": cannot use raw bypass!
  const d::DpResult dp_utf8 = d::dp_encode_one(
      "\xC2\xB0\x7F"
      "SERVO",
      dict);
  CHECK(!dp_utf8.use_raw);
  // 0x80 (1) + 0x7F 0xC2 (2) + 0x7F 0xB0 (2) + 0x7F 0x7F (2) + tok0 (1) = 8
  // bytes
  CHECK(dp_utf8.encoded_bytes == 8U);

  // Measure and pack round-trip check across all DP modes above.
  const std::array<std::string_view, 5> mixed = {
      "",
      "S",
      "SERVO",
      "XSERVO",
      "\xC2\xB0\x7F"
      "SERVO",
  };
  const d::RawMetrics rm = d::measure_raw(mixed.data(), mixed.size());
  const d::ByteTokenMetrics bm =
      d::measure_byte_token(mixed.data(), mixed.size(), dict);
  CHECK(rm.data_bytes == 0U + 1U + 5U + 6U + 8U);
  CHECK(bm.raw_bypass_count == 2U);
  CHECK(bm.encoded_bytes == 0U + 1U + 1U + 3U + 8U);

  std::array<uint8_t, 32> dchars{};
  std::array<uint16_t, 8> doffs{};
  std::array<uint8_t, 32> sdata{};
  std::array<uint16_t, 8> soffs{};
  d::pack_byte_token_into(mixed.data(), mixed.size(), dict, dchars.data(),
                          doffs.data(), sdata.data(), soffs.data());
  CHECK(soffs[mixed.size()] == bm.encoded_bytes);

  const mcu_strtab::ByteTokenTableView view{
      dchars.data(),
      doffs.data(),
      sdata.data(),
      soffs.data(),
      static_cast<uint16_t>(dict.count),
      static_cast<uint16_t>(mixed.size())};
  std::array<char, 32> decoded{};
  for (uint16_t i = 0U; i < mixed.size(); ++i) {
    const size_t n =
        mcu_strtab::byte_token_decode(view, i, decoded.data(), decoded.size());
    CHECK(n == mixed[i].size());
    CHECK(std::string_view(decoded.data(), n) == mixed[i]);
  }
}

// @verifies REQ-STRTAB-HLR-005 [normal, robustness] (test_dict_mining)
// @verifies REQ-STRTAB-LLR-010 [normal, robustness] (test_dict_mining)
void test_dict_mining() {
  namespace d = mcu_strtab::detail;

  // Robustness: nullptr and empty counts.
  const d::ScratchDict d_null = d::build_dictionary(nullptr, 4U);
  CHECK(d_null.count == 0U);
  const std::array<std::string_view, 1> dummy = {"A"};
  const d::ScratchDict d_zero = d::build_dictionary(dummy.data(), 0U);
  CHECK(d_zero.count == 0U);

  // dict_entry_before tie-breaking (usage != vs usage == broken by len).
  d::ScratchDict::Entry ea{};
  ea.usage = 5U;
  ea.len = 4U;
  d::ScratchDict::Entry eb{};
  eb.usage = 3U;
  eb.len = 8U;
  d::ScratchDict::Entry ec{};
  ec.usage = 5U;
  ec.len = 6U;
  CHECK(d::dict_entry_before(ea, eb));
  CHECK(!d::dict_entry_before(eb, ea));
  CHECK(d::dict_entry_before(ec, ea));
  CHECK(!d::dict_entry_before(ea, ec));

  // Structural cuts, overlapping occurrences ("AA_AA_AA"), non-overlapping
  // occurrences in same string ("AB_CD_AB"), alpha<->digit splits, UTF-8
  // candidate rejection, > kMaxTokenLen rejection, > kMaxMinePos rejection, and
  // kMaxCuts cap.
  const std::string many_cuts =
      "A_B_C_D_E_F_G_H_I_J_K_L_M_N_O_P_Q_R_S_T_U_V__W";  // > 32 cuts + "__"
                                                         // dedup
  const std::string long_pos(70U, 'Z');
  const std::string long_pos_with_tail = long_pos.substr(0, 62) + "_TAIL";
  const std::array<std::string_view, 14> tricky = {
      "AA_AA_AA",
      "AA_AA_BB",
      "AA_AA_CC",
      "AA_AA_DD",
      "AB_CD_AB",
      "AB_EF_AB",
      "AB_GH_AB",
      "SERVO1_MIN",
      "SERVO2_MIN",
      "SERVO3_MIN",
      "\xC2\xB0"
      "UTF8_TEST",
      "VERYLONGTOKEN1234567890_X",
      many_cuts,
      long_pos_with_tail,
  };
  const d::ScratchDict d_tricky =
      d::build_dictionary(tricky.data(), tricky.size());
  CHECK(d_tricky.count >= 2U);

  // Trigger Pass 3 pruning: a short token (len 2, e.g. "Q_") that barely wins
  // Pass 2 or gets superseded by longer overlapping tokens in exact DP.
  // Also trigger kMaxCands (768) and kMaxMineStrings (1024).
  std::vector<std::string> storage;
  storage.reserve(1050U);
  for (size_t i = 0U; i < 820U; ++i) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "P%03zu_Q%03zu_R%03zu", i, i, i);
    storage.emplace_back(buf);
  }
  // Add > 230 more strings with repeated prefixes to exceed kMaxMineStrings
  // (1024).
  for (size_t i = 0U; i < 230U; ++i) {
    char buf[32];
    std::snprintf(buf, sizeof(buf), "GRP_A_B_C_D_%03zu", i);
    storage.emplace_back(buf);
  }
  std::vector<std::string_view> views;
  views.reserve(storage.size());
  for (const std::string& s : storage) {
    views.emplace_back(s);
  }
  const d::ScratchDict d_large =
      d::build_dictionary(views.data(), views.size());
  CHECK(d_large.count > 0U);
  CHECK(d_large.count <= d::kMaxTokens);

  // Trigger dict.count == kMaxTokens (127) while occurrences still remain,
  // AND trigger Pass 3 pruning where greedy picks a token later dropped by DP.
  std::vector<std::string> sat_storage;
  sat_storage.reserve(560U);
  for (size_t t = 0U; t < 140U; ++t) {
    for (size_t r = 0U; r < 4U; ++r) {
      char buf[32];
      // Token "T000" (len 4) appears 4x -> net = 4*3 - (4+2) = +6 > 0.
      std::snprintf(buf, sizeof(buf), "T%03zu_%zu", t, r);
      sat_storage.emplace_back(buf);
    }
  }
  std::vector<std::string_view> sat_views;
  sat_views.reserve(sat_storage.size());
  for (const std::string& s : sat_storage) {
    sat_views.emplace_back(s);
  }
  const d::ScratchDict d_sat =
      d::build_dictionary(sat_views.data(), sat_views.size());
  CHECK(d_sat.count == d::kMaxTokens);

  // Trigger Pass 2 overlapping occurrences ("____" produces overlapping "__"
  // at pos 1..3 and 2..4 -> hits both lines 438 and 484 overlap guards),
  // AND trigger Pass 3 insertion sort bubbling a higher-usage shorter token
  // past a lower-usage longer token all the way to index 0 (b == 0)!
  const std::array<std::string_view, 14> overlap_and_sort = {
      "A____1",
      "B____2",
      "C____3",
      "D____4",
      "ABCDEFGHIJKLMNOP_1",
      "ABCDEFGHIJKLMNOP_2",
      "ABCDEFGHIJKLMNOP_3",
      "P0_XY",
      "P1_XY",
      "P2_XY",
      "P3_XY",
      "P4_XY",
      "P5_XY",
      "P6_XY",
  };
  const d::ScratchDict d_overlap =
      d::build_dictionary(overlap_and_sort.data(), overlap_and_sort.size());
  CHECK(d_overlap.count >= 3U);

  // Trigger kMaxOccs (4096) saturation without hitting kMaxCands (768) first:
  // 500 strings sharing ~15 repeated candidates generate > 5000 occurrences.
  std::vector<std::string> occ_storage;
  occ_storage.reserve(500U);
  for (size_t i = 0U; i < 500U; ++i) {
    char buf[40];
    std::snprintf(buf, sizeof(buf), "AA_BB_CC_DD_EE_FF_GG_%03zu", i);
    occ_storage.emplace_back(buf);
  }
  std::vector<std::string_view> occ_views;
  occ_views.reserve(occ_storage.size());
  for (const std::string& s : occ_storage) {
    occ_views.emplace_back(s);
  }
  const d::ScratchDict d_occ =
      d::build_dictionary(occ_views.data(), occ_views.size());
  CHECK(d_occ.count >= 3U);

  // Non-paying freq==2 candidate ("AA" has net_gain = 2*1 - 4 = -2 <= 0):
  // Pass 2 finds best_c == cand_count and breaks cleanly with 0 tokens.
  const std::array<std::string_view, 2> non_paying = {"AA_1", "AA_2"};
  const d::ScratchDict d_non_paying =
      d::build_dictionary(non_paying.data(), non_paying.size());
  CHECK(d_non_paying.count == 0U);

  // Trigger Pass 3 pruning (net <= 0 after DP recount):
  // Greedy selects "ABCD_" (len 5, freq 4 -> net = 4*4 - 7 = +9), then "AB" (or
  // "XY_Z") Let's craft strings where a candidate has net > 0 in greedy (raw
  // bypass ignored in Pass 2!) but in Pass 3 DP, the strings containing it
  // choose raw bypass (because encoded needs 0x80 prefix or only saves 0
  // bytes!), dropping its DP usage to 0 so Pass 3 prunes it! Example: "X_AB"
  // (len 4) repeated 6 times with distinct first chars:
  //   "1_AB", "2_AB", "3_AB", "4_AB", "5_AB", "6_AB"
  //   Candidate "_AB" (len 3, 6 hits -> Pass 2 net = 6*2 - (3+2) = +7 > 0!).
  //   In Pass 3 DP: for "1_AB", first char is literal '1' -> needs 0x80 mode
  //   prefix! Encoded bytes = [0x80, '1', tok("_AB")] = 3 bytes < 4 bytes ->
  //   used! Now try candidate "AB" (len 2, 6 hits -> Pass 2 net = 6*1 - (2+2) =
  //   +2 > 0!): Strings: "1_AB", "2_AB", "3_AB", "4_AB", "5_AB", "6_AB" (where
  //   "_AB" is NOT used, use "1AB", "2AB", "3AB", "4AB", "5AB", "6AB"!). For
  //   "1AB" (len 3): encoded = [0x80, '1', tok("AB")] = 3 bytes == raw 3 bytes
  //   -> RAW BYPASS WINS! So "AB" has usage == 0 in Pass 3 DP -> PRUNED (net <=
  //   0)!
  const std::array<std::string_view, 6> prune_cases = {
      "1AB", "2AB", "3AB", "4AB", "5AB", "6AB",
  };
  const d::ScratchDict d_pruned =
      d::build_dictionary(prune_cases.data(), prune_cases.size());
  CHECK(d_pruned.count == 0U);

  // With 768 candidates in a 1024-slot table (load factor 0.75), same-len
  // collisions happen with probability > 1 - 1e-40. Verify directly via 780
  // uniform-length strings.
  std::vector<std::string> col_storage;
  col_storage.reserve(780U);
  for (size_t i = 0U; i < 780U; ++i) {
    char buf[16];
    std::snprintf(buf, sizeof(buf), "K%03zu", i);
    col_storage.emplace_back(buf);
  }
  std::vector<std::string_view> col_views;
  col_views.reserve(col_storage.size());
  for (const std::string& s : col_storage) {
    col_views.emplace_back(s);
  }
  const d::ScratchDict d_col =
      d::build_dictionary(col_views.data(), col_views.size());
  CHECK(d_col.count == 0U);
}

// @verifies REQ-STRTAB-HLR-006 [normal, robustness] (test_auto_policy)
// @verifies REQ-STRTAB-LLR-012 [normal, robustness] (test_auto_policy)
void test_auto_policy() {
  namespace d = mcu_strtab::detail;

  // select_encoding: explicit overrides and Auto crossover conditions (100%
  // MC/DC).
  CHECK(d::select_encoding(mcu_strtab::Encoding::RawPacked, 1000U, 100U, 10U,
                           256U) == mcu_strtab::Encoding::RawPacked);
  CHECK(d::select_encoding(mcu_strtab::Encoding::ByteToken, 100U, 1000U, 0U,
                           256U) == mcu_strtab::Encoding::ByteToken);
  CHECK(d::select_encoding(mcu_strtab::Encoding::Auto, 1000U, 200U, 0U, 256U) ==
        mcu_strtab::Encoding::RawPacked);
  CHECK(d::select_encoding(mcu_strtab::Encoding::Auto, 500U, 300U, 5U, 256U) ==
        mcu_strtab::Encoding::RawPacked);
  CHECK(d::select_encoding(mcu_strtab::Encoding::Auto, 556U, 300U, 5U, 256U) ==
        mcu_strtab::Encoding::RawPacked);
  CHECK(d::select_encoding(mcu_strtab::Encoding::Auto, 557U, 300U, 5U, 256U) ==
        mcu_strtab::Encoding::ByteToken);

  // select_lookup: explicit overrides and Auto threshold (24 vs 25).
  CHECK(d::select_lookup(mcu_strtab::Lookup::Linear, 500U) ==
        mcu_strtab::Lookup::Linear);
  CHECK(d::select_lookup(mcu_strtab::Lookup::LexBinary, 1U) ==
        mcu_strtab::Lookup::LexBinary);
  CHECK(d::select_lookup(mcu_strtab::Lookup::HashBinary, 1U) ==
        mcu_strtab::Lookup::HashBinary);
  CHECK(d::select_lookup(mcu_strtab::Lookup::Auto, 1U) ==
        mcu_strtab::Lookup::Linear);
  CHECK(d::select_lookup(mcu_strtab::Lookup::Auto, 24U) ==
        mcu_strtab::Lookup::Linear);
  CHECK(d::select_lookup(mcu_strtab::Lookup::Auto, 25U) ==
        mcu_strtab::Lookup::LexBinary);
  CHECK(d::select_lookup(mcu_strtab::Lookup::Auto, 300U) ==
        mcu_strtab::Lookup::LexBinary);

  // compute_index_rodata_bytes across all modes and 8-bit / 16-bit IDs.
  CHECK(d::compute_index_rodata_bytes(mcu_strtab::Lookup::Linear, 100U) == 0U);
  CHECK(d::compute_index_rodata_bytes(mcu_strtab::Lookup::Linear, 300U) == 0U);
  CHECK(d::compute_index_rodata_bytes(mcu_strtab::Lookup::LexBinary, 100U) ==
        100U);
  CHECK(d::compute_index_rodata_bytes(mcu_strtab::Lookup::LexBinary, 300U) ==
        600U);
  CHECK(d::compute_index_rodata_bytes(mcu_strtab::Lookup::HashBinary, 100U) ==
        500U);
  CHECK(d::compute_index_rodata_bytes(mcu_strtab::Lookup::HashBinary, 300U) ==
        1800U);

  // finalize_table_metrics: normal + overflow bounds for fits_offsets MC/DC.
  d::TableMetrics m{};
  m.count = 10U;
  d::finalize_table_metrics(
      m, mcu_strtab::Encoding::RawPacked, mcu_strtab::Lookup::Linear,
      d::RawMetrics{100U, 122U}, d::ByteTokenMetrics{}, 256U);
  CHECK(m.fits_offsets);
  CHECK(m.total_rodata_bytes == 122U);

  d::finalize_table_metrics(
      m, mcu_strtab::Encoding::RawPacked, mcu_strtab::Lookup::Linear,
      d::RawMetrics{70000U, 70022U}, d::ByteTokenMetrics{}, 256U);
  CHECK(!m.fits_offsets);

  d::finalize_table_metrics(
      m, mcu_strtab::Encoding::ByteToken, mcu_strtab::Lookup::LexBinary,
      d::RawMetrics{2000U, 2022U},
      d::ByteTokenMetrics{10U, 100U, 900U, 2U, 1044U}, 256U);
  CHECK(m.fits_offsets);
  CHECK(m.total_rodata_bytes == 1054U);

  d::finalize_table_metrics(
      m, mcu_strtab::Encoding::ByteToken, mcu_strtab::Lookup::LexBinary,
      d::RawMetrics{2000U, 2022U},
      d::ByteTokenMetrics{10U, 70000U, 900U, 2U, 70944U}, 256U);
  CHECK(!m.fits_offsets);

  d::finalize_table_metrics(
      m, mcu_strtab::Encoding::ByteToken, mcu_strtab::Lookup::LexBinary,
      d::RawMetrics{2000U, 2022U},
      d::ByteTokenMetrics{10U, 100U, 70000U, 2U, 70144U}, 256U);
  CHECK(!m.fits_offsets);
}

struct SmallGroupA {
  static constexpr std::array<std::string_view, 6> names = {{
      "SYS_ID",
      "SYS_MODE",
      "SYS_RATE",
      "SYS_LOG",
      "SYS_ARM",
      "SYS_KILL",
  }};
};

struct SmallGroupB {
  static constexpr std::array<std::string_view, 4> names = {{
      "TEMP_\xC2\xB0"
      "C",
      "\xC2\xB0"
      "DEG",
      "DEL\x7F"
      "CHAR",
      "UNIQUE",
  }};
};

struct EmptyStringGroup {
  static constexpr std::array<std::string_view, 1> names = {{""}};
};

// @verifies REQ-STRTAB-HLR-006 [normal, robustness] (test_small_and_auto)
// @verifies REQ-STRTAB-LLR-013 [normal, robustness] (test_small_and_auto)
void test_small_and_auto() {
  // Small multi-group AutoStringTable -> resolves to RawPacked + Linear.
  using SmallAuto = mcu_strtab::AutoStringTable<SmallGroupA, SmallGroupB>;
  static_assert(SmallAuto::kCount == 10U);
  static_assert(SmallAuto::kEncoding == mcu_strtab::Encoding::RawPacked);
  static_assert(SmallAuto::kLookup == mcu_strtab::Lookup::Linear);
  static_assert(SmallAuto::group_offset<SmallGroupA>() == 0U);
  static_assert(SmallAuto::group_offset<SmallGroupB>() == 6U);
  CHECK(SmallAuto::group_offset<SmallGroupA>() == 0U);
  CHECK(SmallAuto::group_offset<SmallGroupB>() == 6U);

  const auto expected =
      mcu_strtab::detail::concat_groups<SmallGroupA, SmallGroupB>();
  verify_compiled_table<SmallAuto, SmallGroupA, SmallGroupB>(expected);

  // Forced ByteToken + Linear / LexBinary / HashBinary on small UTF-8 + 0x7F
  // set.
  using SmallBtLin =
      mcu_strtab::CompiledStringTable<mcu_strtab::Encoding::ByteToken,
                                      mcu_strtab::Lookup::Linear, SmallGroupA,
                                      SmallGroupB>;
  static_assert(SmallBtLin::kEncoding == mcu_strtab::Encoding::ByteToken);
  static_assert(SmallBtLin::kLookup == mcu_strtab::Lookup::Linear);
  CHECK(SmallBtLin::group_offset<SmallGroupB>() == 6U);
  verify_compiled_table<SmallBtLin, SmallGroupA, SmallGroupB>(expected);

  using SmallBtLex =
      mcu_strtab::CompiledStringTable<mcu_strtab::Encoding::ByteToken,
                                      mcu_strtab::Lookup::LexBinary,
                                      SmallGroupA, SmallGroupB>;
  static_assert(SmallBtLex::kLookup == mcu_strtab::Lookup::LexBinary);
  CHECK(SmallBtLex::group_offset<SmallGroupA>() == 0U);
  verify_compiled_table<SmallBtLex, SmallGroupA, SmallGroupB>(expected);

  using SmallBtHash =
      mcu_strtab::CompiledStringTable<mcu_strtab::Encoding::ByteToken,
                                      mcu_strtab::Lookup::HashBinary,
                                      SmallGroupA, SmallGroupB>;
  static_assert(SmallBtHash::kLookup == mcu_strtab::Lookup::HashBinary);
  CHECK(SmallBtHash::group_offset<SmallGroupB>() == 6U);
  verify_compiled_table<SmallBtHash, SmallGroupA, SmallGroupB>(expected);

  // Forced RawPacked + LexBinary and HashBinary on small set (u8 IDs).
  using SmallRawLex =
      mcu_strtab::CompiledStringTable<mcu_strtab::Encoding::RawPacked,
                                      mcu_strtab::Lookup::LexBinary,
                                      SmallGroupA, SmallGroupB>;
  CHECK(SmallRawLex::group_offset<SmallGroupA>() == 0U);
  verify_compiled_table<SmallRawLex, SmallGroupA, SmallGroupB>(expected);

  using SmallRawHash =
      mcu_strtab::CompiledStringTable<mcu_strtab::Encoding::RawPacked,
                                      mcu_strtab::Lookup::HashBinary,
                                      SmallGroupA, SmallGroupB>;
  CHECK(SmallRawHash::group_offset<SmallGroupB>() == 6U);
  verify_compiled_table<SmallRawHash, SmallGroupA, SmallGroupB>(expected);

  // Single empty string table: verifies non-null 1-byte sentinel storage
  // arrays!
  using EmptyRaw = mcu_strtab::AutoStringTable<EmptyStringGroup>;
  static_assert(EmptyRaw::kCount == 1U);
  static_assert(EmptyRaw::kRawBytes == 0U);
  static_assert(EmptyRaw::kEncoding == mcu_strtab::Encoding::RawPacked);
  CHECK(EmptyRaw::group_offset<EmptyStringGroup>() == 0U);
  verify_compiled_table<EmptyRaw, EmptyStringGroup>(EmptyStringGroup::names);

  using EmptyBt =
      mcu_strtab::CompiledStringTable<mcu_strtab::Encoding::ByteToken,
                                      mcu_strtab::Lookup::Linear,
                                      EmptyStringGroup>;
  static_assert(EmptyBt::kEncodedBytes == 0U);
  static_assert(EmptyBt::kDictTokens == 0U);
  CHECK(EmptyBt::group_offset<EmptyStringGroup>() == 0U);
  verify_compiled_table<EmptyBt, EmptyStringGroup>(EmptyStringGroup::names);
}

// @verifies REQ-STRTAB-HLR-006 [normal, robustness] (test_airside_220)
// @verifies REQ-STRTAB-LLR-013 [normal, robustness] (test_airside_220)
void test_airside_220() {
  using AirsideAuto = mcu_strtab::AutoStringTable<
      test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema>;

  static_assert(AirsideAuto::kCount == 220U);
  static_assert(AirsideAuto::kEncoding == mcu_strtab::Encoding::ByteToken);
  static_assert(AirsideAuto::kLookup == mcu_strtab::Lookup::LexBinary);
  static_assert(AirsideAuto::kDictTokens > 20U);
  static_assert(AirsideAuto::kStorageRodataBytes +
                    mcu_strtab::kDefaultByteTokenCodeOverheadBytes <
                AirsideAuto::kRawRodataBytes);
  static_assert(AirsideAuto::group_offset<test_schema::SysParamSchema>() == 0U);
  static_assert(AirsideAuto::group_offset<test_schema::ServoParamSchema>() ==
                71U);
  static_assert(AirsideAuto::group_offset<test_schema::HitlParamSchema>() ==
                218U);

  CHECK(AirsideAuto::group_offset<test_schema::SysParamSchema>() == 0U);
  CHECK(AirsideAuto::group_offset<test_schema::ServoParamSchema>() == 71U);
  CHECK(AirsideAuto::group_offset<test_schema::HitlParamSchema>() == 218U);

  const auto expected = mcu_strtab::detail::concat_groups<
      test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema>();

  verify_compiled_table<
      AirsideAuto, test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema>(expected);
}

// @verifies REQ-STRTAB-HLR-004 [normal, robustness] (test_wide_u16_ids)
// @verifies REQ-STRTAB-HLR-006 [normal, robustness] (test_wide_u16_ids)
// @verifies REQ-STRTAB-LLR-007 [normal, robustness] (test_wide_u16_ids)
// @verifies REQ-STRTAB-LLR-008 [normal, robustness] (test_wide_u16_ids)
// @verifies REQ-STRTAB-LLR-013 [normal, robustness] (test_wide_u16_ids)
void test_wide_u16_ids() {
  using WideAuto = mcu_strtab::AutoStringTable<
      test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema, test_schema::NavExtraParamSchema>;

  static_assert(WideAuto::kCount == 264U);
  static_assert(WideAuto::kEncoding == mcu_strtab::Encoding::ByteToken);
  static_assert(WideAuto::kLookup == mcu_strtab::Lookup::LexBinary);
  static_assert(WideAuto::kIndexRodataBytes == 264U * sizeof(uint16_t));
  static_assert(WideAuto::group_offset<test_schema::NavExtraParamSchema>() ==
                220U);
  CHECK(WideAuto::group_offset<test_schema::NavExtraParamSchema>() == 220U);

  const auto expected = mcu_strtab::detail::concat_groups<
      test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema, test_schema::NavExtraParamSchema>();

  verify_compiled_table<
      WideAuto, test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema, test_schema::NavExtraParamSchema>(expected);

  // Also test u16 IDs with RawPacked+LexBinary, RawPacked+HashBinary, and
  // ByteToken+HashBinary so every 16-bit CompiledStringTable dispatch arm is
  // covered.
  using WideRawLex = mcu_strtab::CompiledStringTable<
      mcu_strtab::Encoding::RawPacked, mcu_strtab::Lookup::LexBinary,
      test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema, test_schema::NavExtraParamSchema>;
  CHECK(WideRawLex::group_offset<test_schema::NavExtraParamSchema>() == 220U);
  verify_compiled_table<
      WideRawLex, test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema, test_schema::NavExtraParamSchema>(expected);

  using WideRawHash = mcu_strtab::CompiledStringTable<
      mcu_strtab::Encoding::RawPacked, mcu_strtab::Lookup::HashBinary,
      test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema, test_schema::NavExtraParamSchema>;
  static_assert(WideRawHash::kIndexRodataBytes ==
                264U * (sizeof(uint32_t) + sizeof(uint16_t)));
  CHECK(WideRawHash::group_offset<test_schema::NavExtraParamSchema>() == 220U);
  verify_compiled_table<
      WideRawHash, test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema, test_schema::NavExtraParamSchema>(expected);

  using WideBtHash = mcu_strtab::CompiledStringTable<
      mcu_strtab::Encoding::ByteToken, mcu_strtab::Lookup::HashBinary,
      test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema, test_schema::NavExtraParamSchema>;
  CHECK(WideBtHash::group_offset<test_schema::NavExtraParamSchema>() == 220U);
  verify_compiled_table<
      WideBtHash, test_schema::SysParamSchema, test_schema::SupParamSchema,
      test_schema::ActParamSchema, test_schema::ServoParamSchema,
      test_schema::CtlParamSchema, test_schema::PlnParamSchema,
      test_schema::CanParamSchema, test_schema::LogParamSchema,
      test_schema::HitlParamSchema, test_schema::NavExtraParamSchema>(expected);
}

struct TestEntry {
  const char* name;
  void (*fn)();
};

constexpr std::array<TestEntry, 8> kTests = {{
    {"test_fnv1a_32", test_fnv1a_32},
    {"test_raw_runtime", test_raw_runtime},
    {"test_byte_token_rt", test_byte_token_rt},
    {"test_lookup_modes", test_lookup_modes},
    {"test_builder_core", test_builder_core},
    {"test_dict_mining", test_dict_mining},
    {"test_auto_policy", test_auto_policy},
    {"test_small_and_auto", test_small_and_auto},
}};

constexpr std::array<TestEntry, 2> kLargeTests = {{
    {"test_airside_220", test_airside_220},
    {"test_wide_u16_ids", test_wide_u16_ids},
}};

}  // namespace

int main(int argc, char** argv) {
  const char* filter = (argc > 1) ? argv[1] : nullptr;
  bool matched = false;

  for (const TestEntry& t : kTests) {
    if ((filter == nullptr) || (std::strcmp(filter, t.name) == 0)) {
      matched = true;
      t.fn();
    }
  }
  for (const TestEntry& t : kLargeTests) {
    if ((filter == nullptr) || (std::strcmp(filter, t.name) == 0)) {
      matched = true;
      t.fn();
    }
  }

  if (!matched) {
    std::fprintf(stderr, "Unknown test case: %s\n", filter);
    return 2;
  }
  if (g_failures != 0) {
    std::fprintf(stderr, "FAILED (%d failure(s))\n", g_failures);
    return 1;
  }
  std::printf("PASS (%s)\n", (filter != nullptr) ? filter : "all");
  return 0;
}
