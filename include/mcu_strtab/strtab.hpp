#ifndef MCU_STRTAB_STRTAB_HPP
#define MCU_STRTAB_STRTAB_HPP

// Public compile-time dictionary-packed MCU string table API for
// sfwa/mcu-strtab.
//
// Option 1 architecture:
//   Each subsystem declares an immutable constexpr group struct in its header:
//     struct ImuParams {
//       static constexpr std::array<std::string_view, 3> names = {
//           "IMU_ACC_BIAS_X", "IMU_ACC_BIAS_Y", "IMU_ACC_BIAS_Z"};
//     };
//   A single translation unit instantiates `CompiledStringTable` (or the
//   convenience alias `AutoStringTable`) over the enabled groups. All
//   dictionary mining, DP encoding, index construction, duplicate detection,
//   and 32-bit FNV-1a collision verification happen strictly at compile time.
//
// @implements REQ-STRTAB-HLR-006, REQ-STRTAB-LLR-013
// @implements CON-STRTAB-001, CON-STRTAB-002

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>
#include <type_traits>

#include "mcu_strtab/builder.hpp"
#include "mcu_strtab/runtime.hpp"
#include "mcu_strtab/version.hpp"

namespace mcu_strtab {
namespace detail {

template <typename Target, typename... Groups>
struct GroupPresent {
  static constexpr bool value = (std::is_same_v<Target, Groups> || ...);
};

template <typename Target, typename... Groups>
struct GroupOffset;

template <typename Target, typename First, typename... Rest>
struct GroupOffset<Target, First, Rest...> {
  static constexpr uint16_t value = static_cast<uint16_t>(
      First::names.size() + GroupOffset<Target, Rest...>::value);
};

template <typename Target, typename... Rest>
struct GroupOffset<Target, Target, Rest...> {
  static constexpr uint16_t value = 0U;
};

template <size_t Total, size_t K>
inline constexpr void append_group_names(
    std::array<std::string_view, Total>& dst, size_t& pos,
    const std::array<std::string_view, K>& src) noexcept {
  for (size_t i = 0U; i < K; ++i) {
    dst[pos] = src[i];
    ++pos;
  }
}

template <typename... Groups>
inline constexpr auto concat_groups() noexcept {
  constexpr size_t kTotal = (Groups::names.size() + ...);
  std::array<std::string_view, kTotal> out{};
  size_t pos = 0U;
  (append_group_names(out, pos, Groups::names), ...);
  return out;
}

struct TableMetrics {
  size_t count = 0U;
  size_t max_name_len = 0U;
  bool no_duplicates = false;
  bool no_hash_collisions = false;
  bool fits_offsets = false;
  Encoding resolved_encoding = Encoding::RawPacked;
  Lookup resolved_lookup = Lookup::Linear;
  size_t raw_data_bytes = 0U;
  size_t raw_rodata_bytes = 0U;
  size_t dict_tokens = 0U;
  size_t dict_char_bytes = 0U;
  size_t encoded_bytes = 0U;
  size_t raw_bypass_count = 0U;
  size_t storage_rodata_bytes = 0U;
  size_t index_rodata_bytes = 0U;
  size_t total_rodata_bytes = 0U;
};

// Non-templated finalizer for TableMetrics so encoding-selection branches live
// in a single instantiation rather than per-table template instantiations.
inline constexpr void finalize_table_metrics(
    TableMetrics& m, Encoding requested_enc, Lookup requested_lookup,
    const RawMetrics& raw, const ByteTokenMetrics& bt,
    size_t code_overhead_bytes) noexcept {
  m.raw_data_bytes = raw.data_bytes;
  m.raw_rodata_bytes = raw.rodata_bytes;
  m.resolved_encoding =
      select_encoding(requested_enc, raw.rodata_bytes, bt.rodata_bytes,
                      bt.dict_tokens, code_overhead_bytes);
  m.resolved_lookup = select_lookup(requested_lookup, m.count);
  m.index_rodata_bytes = compute_index_rodata_bytes(m.resolved_lookup, m.count);
  if (m.resolved_encoding == Encoding::ByteToken) {
    m.dict_tokens = bt.dict_tokens;
    m.dict_char_bytes = bt.dict_char_bytes;
    m.encoded_bytes = bt.encoded_bytes;
    m.raw_bypass_count = bt.raw_bypass_count;
    m.storage_rodata_bytes = bt.rodata_bytes;
    m.fits_offsets =
        (bt.dict_char_bytes <= 0xFFFFU) && (bt.encoded_bytes <= 0xFFFFU);
  } else {
    m.dict_tokens = 0U;
    m.dict_char_bytes = 0U;
    m.encoded_bytes = raw.data_bytes;
    m.raw_bypass_count = m.count;
    m.storage_rodata_bytes = raw.rodata_bytes;
    m.fits_offsets = (raw.data_bytes <= 0xFFFFU);
  }
  m.total_rodata_bytes = m.storage_rodata_bytes + m.index_rodata_bytes;
}

struct BaseCheck {
  size_t count = 0U;
  size_t max_name_len = 0U;
  bool no_duplicates = false;
  bool no_hash_collisions = false;
  RawMetrics raw{};
};

template <typename... Groups>
inline constexpr BaseCheck compute_base_check() noexcept {
  constexpr size_t kTotal = (Groups::names.size() + ...);
  const auto names = concat_groups<Groups...>();

  BaseCheck c{};
  c.count = kTotal;
  c.max_name_len = max_string_len(names.data(), kTotal);

  std::array<uint16_t, kTotal> lex_ids{};
  build_lex_order_into(names.data(), kTotal, lex_ids.data());
  c.no_duplicates = has_no_duplicates(names.data(), lex_ids.data(), kTotal);

  std::array<HashEntry, kTotal> hashes{};
  build_sorted_hashes_into(names.data(), kTotal, hashes.data());
  c.no_hash_collisions = has_no_hash_collisions(hashes.data(), kTotal);

  c.raw = measure_raw(names.data(), kTotal);
  return c;
}

template <typename... Groups>
inline constexpr ScratchDict mine_group_dict() noexcept {
  constexpr size_t kTotal = (Groups::names.size() + ...);
  const auto names = concat_groups<Groups...>();
  return mine_dictionary(names.data(), kTotal);
}

template <typename... Groups>
inline constexpr ScratchDict prune_group_dict(const ScratchDict& raw) noexcept {
  constexpr size_t kTotal = (Groups::names.size() + ...);
  const auto names = concat_groups<Groups...>();
  return prune_dictionary(names.data(), kTotal, raw);
}

template <typename... Groups>
struct DictCache {
  static constexpr ScratchDict kRawDict = mine_group_dict<Groups...>();
  static constexpr ScratchDict kDict = prune_group_dict<Groups...>(kRawDict);
};

template <Encoding Enc, Lookup Mode, typename... Groups>
inline constexpr TableMetrics compute_table_metrics(
    const BaseCheck& base) noexcept {
  constexpr size_t kTotal = (Groups::names.size() + ...);

  TableMetrics m{};
  m.count = base.count;
  m.max_name_len = base.max_name_len;
  m.no_duplicates = base.no_duplicates;
  m.no_hash_collisions = base.no_hash_collisions;

  ByteTokenMetrics bt{};
  if constexpr (Enc != Encoding::RawPacked) {
    const auto names = concat_groups<Groups...>();
    bt = measure_byte_token(names.data(), kTotal, DictCache<Groups...>::kDict);
  }

  finalize_table_metrics(m, Enc, Mode, base.raw, bt,
                         kDefaultByteTokenCodeOverheadBytes);
  return m;
}

template <size_t Count, size_t DataBytes>
struct RawStorage {
  static constexpr size_t kDataArrSize = (DataBytes > 0U) ? DataBytes : 1U;
  std::array<uint8_t, kDataArrSize> data{};
  std::array<uint16_t, Count + 1U> offsets{};
};

template <size_t Count, size_t DictTokens, size_t DictBytes, size_t EncBytes>
struct ByteTokenStorage {
  static constexpr size_t kDictArrSize = (DictBytes > 0U) ? DictBytes : 1U;
  static constexpr size_t kStrArrSize = (EncBytes > 0U) ? EncBytes : 1U;
  std::array<uint8_t, kDictArrSize> dict_chars{};
  std::array<uint16_t, DictTokens + 1U> dict_offsets{};
  std::array<uint8_t, kStrArrSize> str_data{};
  std::array<uint16_t, Count + 1U> str_offsets{};
};

struct EmptyIndex {
  uint8_t unused = 0U;
};

template <size_t Count, typename IdT>
struct LexIndex {
  std::array<IdT, Count> ids{};
};

template <size_t Count, typename IdT>
struct HashIndex {
  std::array<uint32_t, Count> hashes{};
  std::array<IdT, Count> ids{};
};

template <size_t Count, size_t DataBytes, typename... Groups>
inline constexpr RawStorage<Count, DataBytes> build_raw_storage() noexcept {
  const auto names = concat_groups<Groups...>();
  RawStorage<Count, DataBytes> storage{};
  pack_raw_into(names.data(), Count, storage.data.data(),
                storage.offsets.data());
  return storage;
}

template <size_t Count, size_t DictTokens, size_t DictBytes, size_t EncBytes,
          typename... Groups>
inline constexpr ByteTokenStorage<Count, DictTokens, DictBytes, EncBytes>
build_byte_token_storage() noexcept {
  const auto names = concat_groups<Groups...>();
  ByteTokenStorage<Count, DictTokens, DictBytes, EncBytes> storage{};
  pack_byte_token_into(names.data(), Count, DictCache<Groups...>::kDict,
                       storage.dict_chars.data(), storage.dict_offsets.data(),
                       storage.str_data.data(), storage.str_offsets.data());
  return storage;
}

template <size_t Count, typename IdT, typename... Groups>
inline constexpr LexIndex<Count, IdT> build_lex_index() noexcept {
  const auto names = concat_groups<Groups...>();
  std::array<uint16_t, Count> wide_ids{};
  build_lex_order_into(names.data(), Count, wide_ids.data());
  LexIndex<Count, IdT> idx{};
  for (size_t i = 0U; i < Count; ++i) {
    idx.ids[i] = static_cast<IdT>(wide_ids[i]);
  }
  return idx;
}

template <size_t Count, typename IdT, typename... Groups>
inline constexpr HashIndex<Count, IdT> build_hash_index() noexcept {
  const auto names = concat_groups<Groups...>();
  std::array<HashEntry, Count> sorted{};
  build_sorted_hashes_into(names.data(), Count, sorted.data());
  HashIndex<Count, IdT> idx{};
  for (size_t i = 0U; i < Count; ++i) {
    idx.hashes[i] = sorted[i].hash;
    idx.ids[i] = static_cast<IdT>(sorted[i].id);
  }
  return idx;
}

template <Encoding ResolvedEnc, size_t Count, size_t DictTokens,
          size_t DictBytes, size_t EncBytes, typename... Groups>
inline constexpr auto build_table_storage() noexcept {
  if constexpr (ResolvedEnc == Encoding::RawPacked) {
    return build_raw_storage<Count, EncBytes, Groups...>();
  } else {
    return build_byte_token_storage<Count, DictTokens, DictBytes, EncBytes,
                                    Groups...>();
  }
}

template <Lookup ResolvedLookup, size_t Count, typename IdT, typename... Groups>
inline constexpr auto build_table_index() noexcept {
  if constexpr (ResolvedLookup == Lookup::Linear) {
    return EmptyIndex{};
  } else if constexpr (ResolvedLookup == Lookup::LexBinary) {
    return build_lex_index<Count, IdT, Groups...>();
  } else {
    return build_hash_index<Count, IdT, Groups...>();
  }
}

template <Encoding ResolvedEnc, uint16_t Count, uint16_t DictTokens,
          typename StorageT>
inline constexpr auto make_table_view(const StorageT& storage) noexcept {
  if constexpr (ResolvedEnc == Encoding::RawPacked) {
    return RawTableView{storage.data.data(), storage.offsets.data(), Count};
  } else {
    return ByteTokenTableView{storage.dict_chars.data(),
                              storage.dict_offsets.data(),
                              storage.str_data.data(),
                              storage.str_offsets.data(),
                              DictTokens,
                              Count};
  }
}

}  // namespace detail

// Compile-time merged, immutable string table backed strictly by .rodata.
// @implements REQ-STRTAB-HLR-006, REQ-STRTAB-LLR-013
template <Encoding Enc, Lookup Mode, typename... Groups>
class CompiledStringTable {
  static_assert(sizeof...(Groups) > 0U,
                "mcu_strtab: at least one group must be provided");

  static constexpr size_t kTotalCount = (Groups::names.size() + ...);
  static_assert(kTotalCount > 0U,
                "mcu_strtab: at least one string must be registered");
  static_assert(kTotalCount <= static_cast<size_t>(kMaxEntries),
                "mcu_strtab: table exceeds kMaxEntries (65534)");

  static constexpr detail::BaseCheck kBaseCheck =
      detail::compute_base_check<Groups...>();

  static_assert(kBaseCheck.max_name_len <= detail::kMaxStrLen,
                "mcu_strtab: string exceeds maximum supported length (96)");
  static_assert(kBaseCheck.no_duplicates,
                "mcu_strtab: duplicate string detected across groups");
  static_assert(kBaseCheck.no_hash_collisions,
                "mcu_strtab: 32-bit FNV-1a hash collision detected");

  static constexpr detail::TableMetrics kMetrics =
      detail::compute_table_metrics<Enc, Mode, Groups...>(kBaseCheck);

  static_assert(kMetrics.fits_offsets,
                "mcu_strtab: packed storage exceeds uint16_t offset range");

  using IdT = std::conditional_t<(kTotalCount <= 255U), uint8_t, uint16_t>;

 public:
  static constexpr uint16_t kCount = static_cast<uint16_t>(kTotalCount);
  static constexpr Encoding kRequestedEncoding = Enc;
  static constexpr Encoding kEncoding = kMetrics.resolved_encoding;
  static constexpr Lookup kRequestedLookup = Mode;
  static constexpr Lookup kLookup = kMetrics.resolved_lookup;
  static constexpr size_t kRawBytes = kMetrics.raw_data_bytes;
  static constexpr size_t kRawRodataBytes = kMetrics.raw_rodata_bytes;
  static constexpr size_t kDictTokens = kMetrics.dict_tokens;
  static constexpr size_t kDictCharBytes = kMetrics.dict_char_bytes;
  static constexpr size_t kEncodedBytes = kMetrics.encoded_bytes;
  static constexpr size_t kRawBypassCount = kMetrics.raw_bypass_count;
  static constexpr size_t kStorageRodataBytes = kMetrics.storage_rodata_bytes;
  static constexpr size_t kIndexRodataBytes = kMetrics.index_rodata_bytes;
  static constexpr size_t kRodataBytes = kMetrics.total_rodata_bytes;
  static constexpr size_t kMaxNameLen = kMetrics.max_name_len;

 private:
  static constexpr auto kStorage =
      detail::build_table_storage<kEncoding, kTotalCount, kDictTokens,
                                  kDictCharBytes, kEncodedBytes, Groups...>();

  static constexpr auto kIndex =
      detail::build_table_index<kLookup, kTotalCount, IdT, Groups...>();

  static constexpr auto kView =
      detail::make_table_view<kEncoding, kCount,
                              static_cast<uint16_t>(kDictTokens)>(kStorage);

 public:
  // Compile-time base ID of a registered group within this merged table.
  template <typename TargetGroup>
  static constexpr uint16_t group_offset() noexcept {
    static_assert(detail::GroupPresent<TargetGroup, Groups...>::value,
                  "mcu_strtab: group is not registered in this table");
    return detail::GroupOffset<TargetGroup, Groups...>::value;
  }

  // Zero-allocation 3-way unsigned-byte comparison of entry `id` against
  // `wire[0..wire_len)`.
  static int compare(uint16_t id, const char* wire, size_t wire_len) noexcept {
    if constexpr (kEncoding == Encoding::RawPacked) {
      return raw_compare(kView, id, wire, wire_len);
    } else {
      return byte_token_compare(kView, id, wire, wire_len);
    }
  }

  static int compare(uint16_t id, std::string_view wire) noexcept {
    return compare(id, wire.data(), wire.size());
  }

  // Zero-allocation equality check of entry `id` against `wire[0..wire_len)`.
  static bool equals(uint16_t id, const char* wire, size_t wire_len) noexcept {
    if constexpr (kEncoding == Encoding::RawPacked) {
      return raw_equals(kView, id, wire, wire_len);
    } else {
      return byte_token_equals(kView, id, wire, wire_len);
    }
  }

  static bool equals(uint16_t id, std::string_view wire) noexcept {
    return equals(id, wire.data(), wire.size());
  }

  // Looks up `wire[0..wire_len)` and returns its global ID in [0, kCount), or
  // kNotFound (0xFFFF) if absent.
  static uint16_t find(const char* wire, size_t wire_len) noexcept {
    if constexpr (kLookup == Lookup::Linear) {
      return find_linear(kView, wire, wire_len);
    } else if constexpr (kLookup == Lookup::LexBinary) {
      if constexpr (sizeof(IdT) == 1U) {
        return find_lex_binary_u8(kView, kIndex.ids.data(), wire, wire_len);
      } else {
        return find_lex_binary_u16(kView, kIndex.ids.data(), wire, wire_len);
      }
    } else {
      if constexpr (sizeof(IdT) == 1U) {
        return find_hash_binary_u8(kView, kIndex.hashes.data(),
                                   kIndex.ids.data(), wire, wire_len);
      } else {
        return find_hash_binary_u16(kView, kIndex.hashes.data(),
                                    kIndex.ids.data(), wire, wire_len);
      }
    }
  }

  static uint16_t find(std::string_view wire) noexcept {
    return find(wire.data(), wire.size());
  }

  // Decodes entry `id` into `out[0..out_cap)` (NUL-terminated when
  // out != nullptr && out_cap > 0). Returns the full decoded string length.
  static size_t decode(uint16_t id, char* out, size_t out_cap) noexcept {
    if constexpr (kEncoding == Encoding::RawPacked) {
      return raw_decode(kView, id, out, out_cap);
    } else {
      return byte_token_decode(kView, id, out, out_cap);
    }
  }
};

// Convenience alias selecting both optimal encoding and optimal lookup at
// compile time.
template <typename... Groups>
using AutoStringTable =
    CompiledStringTable<Encoding::Auto, Lookup::Auto, Groups...>;

}  // namespace mcu_strtab

#endif
