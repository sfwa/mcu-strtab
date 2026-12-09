#ifndef MCU_STRTAB_BUILDER_HPP
#define MCU_STRTAB_BUILDER_HPP

// Non-templated constexpr compile-time string table builder for
// sfwa/mcu-strtab:
//   - Structural substring candidate extraction (underscore & alpha/digit cuts)
//   - Greedy non-overlapping dictionary mining with exact-DP usage pruning
//   - Exact 1D DP ByteToken minimum-byte encoding with leading-bit raw bypass
//   - Flat .rodata packing for RawPacked and ByteToken representations
//   - Lexicographic & 32-bit FNV-1a hash index construction + uniqueness checks
//   - Total-Flash automatic Encoding::Auto and Lookup::Auto selection
//
// All helpers are non-templated constexpr functions callable at both compile
// time (during CompiledStringTable instantiation) and runtime (for host MC/DC
// verification).
//
// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-HLR-006
// @implements REQ-STRTAB-LLR-009, REQ-STRTAB-LLR-010, REQ-STRTAB-LLR-011
// @implements REQ-STRTAB-LLR-012, CON-STRTAB-001, CON-STRTAB-002

#include <array>
#include <cstddef>
#include <cstdint>
#include <string_view>

#include "mcu_strtab/runtime.hpp"

namespace mcu_strtab {
namespace detail {

inline constexpr size_t kMaxTokens = 127U;
inline constexpr size_t kMaxTokenLen = 16U;
inline constexpr size_t kMaxStrLen = 96U;
inline constexpr size_t kMaxMineStrings = 1024U;
inline constexpr size_t kMaxMinePos = 64U;
inline constexpr size_t kMaxCands = 768U;
inline constexpr size_t kHtSize = 1024U;
inline constexpr size_t kMaxOccs = 4096U;
inline constexpr size_t kMaxCuts = 32U;

inline constexpr uint8_t kRawBypassLimit = 0x80U;
inline constexpr uint8_t kModePrefixByte = 0x80U;
inline constexpr uint8_t kTokenBaseByte = 0x81U;
inline constexpr uint8_t kEscapeByte = 0x7FU;
inline constexpr uint8_t kNoToken = 0xFFU;

// Compile-time scratch dictionary built by build_dictionary().
struct ScratchDict {
  struct Entry {
    std::array<char, kMaxTokenLen> chars{};
    uint8_t len = 0U;
    uint16_t usage = 0U;
    uint8_t next_same_first = kNoToken;
  };

  std::array<Entry, kMaxTokens> entries{};
  std::array<uint8_t, 128U> head_by_first{};
  size_t count = 0U;
};

struct Candidate {
  std::array<char, kMaxTokenLen> chars{};
  uint8_t len = 0U;
  uint16_t freq = 0U;
  bool used = false;
};

struct Occurrence {
  uint16_t str_idx = 0U;
  uint16_t cand_idx = 0U;
  uint8_t pos = 0U;
  uint8_t len = 0U;
};

struct MineScratch {
  std::array<Candidate, kMaxCands> cands{};
  std::array<uint16_t, kHtSize> ht{};
  std::array<Occurrence, kMaxOccs> occs{};
  size_t cand_count = 0U;
  size_t occ_count = 0U;
};

// Output of exact 1D DP encoding for one string.
struct DpResult {
  std::array<int16_t, kMaxStrLen> step_tok{};
  uint16_t encoded_bytes = 0U;
  bool use_raw = false;
};

// Entry in a sorted FNV-1a 32-bit hash table.
struct HashEntry {
  uint32_t hash = 0U;
  uint16_t id = 0U;
};

// Compile-time size metrics for RawPacked representation.
struct RawMetrics {
  size_t data_bytes = 0U;
  size_t rodata_bytes = 0U;
};

// Compile-time size metrics for ByteToken representation.
struct ByteTokenMetrics {
  size_t dict_tokens = 0U;
  size_t dict_char_bytes = 0U;
  size_t encoded_bytes = 0U;
  size_t raw_bypass_count = 0U;
  size_t rodata_bytes = 0U;
};

// @implements REQ-STRTAB-LLR-009
inline constexpr bool is_ascii_alpha(char c) noexcept {
  const uint8_t b = static_cast<uint8_t>(c);
  const bool upper =
      (b >= static_cast<uint8_t>('A')) && (b <= static_cast<uint8_t>('Z'));
  const bool lower =
      (b >= static_cast<uint8_t>('a')) && (b <= static_cast<uint8_t>('z'));
  return upper || lower;
}

// @implements REQ-STRTAB-LLR-009
inline constexpr bool is_ascii_digit(char c) noexcept {
  const uint8_t b = static_cast<uint8_t>(c);
  return (b >= static_cast<uint8_t>('0')) && (b <= static_cast<uint8_t>('9'));
}

// Unsigned-byte 3-way lexicographic comparison of two string_views.
// @implements REQ-STRTAB-LLR-009
inline constexpr int cmp_sv(std::string_view a, std::string_view b) noexcept {
  const size_t n = (a.size() < b.size()) ? a.size() : b.size();
  for (size_t i = 0U; i < n; ++i) {
    const uint8_t ca = static_cast<uint8_t>(a[i]);
    const uint8_t cb = static_cast<uint8_t>(b[i]);
    if (ca != cb) {
      return (ca < cb) ? -1 : 1;
    }
  }
  if (a.size() != b.size()) {
    return (a.size() < b.size()) ? -1 : 1;
  }
  return 0;
}

// @implements REQ-STRTAB-LLR-010
inline constexpr void rebuild_first_index(ScratchDict& dict) noexcept {
  for (size_t c = 0U; c < 128U; ++c) {
    dict.head_by_first[c] = kNoToken;
  }
  for (size_t idx = dict.count; idx > 0U; --idx) {
    const size_t t = idx - 1U;
    dict.entries[t].next_same_first = kNoToken;
    const uint8_t c0 = static_cast<uint8_t>(dict.entries[t].chars[0]);
    if (c0 < 128U) {
      dict.entries[t].next_same_first = dict.head_by_first[c0];
      dict.head_by_first[c0] = static_cast<uint8_t>(t);
    }
  }
}

// @implements REQ-STRTAB-LLR-011
inline constexpr size_t literal_encoded_bytes(uint8_t b) noexcept {
  return (b >= kEscapeByte) ? 2U : 1U;
}

// Exact 1D DP parse for ByteToken encoding using dict.head_by_first for O(1)
// candidate lookup by starting byte.
// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-011
inline constexpr DpResult dp_encode_one(std::string_view s,
                                        const ScratchDict& dict) noexcept {
  DpResult res{};
  const size_t n = s.size();
  if ((n == 0U) || (n > kMaxStrLen)) {
    res.use_raw = true;
    res.encoded_bytes = static_cast<uint16_t>(n);
    return res;
  }

  std::array<uint16_t, kMaxStrLen + 1U> cost_arr{};
  std::array<int16_t, kMaxStrLen> choice_arr{};
  uint16_t* const cost = cost_arr.data();
  int16_t* const choice = choice_arr.data();
  const ScratchDict::Entry* const entries = dict.entries.data();
  const uint8_t* const heads = dict.head_by_first.data();
  const char* const s_data = s.data();
  cost[n] = 0U;

  for (size_t idx = n; idx > 0U; --idx) {
    const size_t i = idx - 1U;
    const uint8_t b = static_cast<uint8_t>(s_data[i]);
    uint16_t best_c = static_cast<uint16_t>(literal_encoded_bytes(b) +
                                            static_cast<size_t>(cost[i + 1U]));
    int16_t best_t = -1;

    if (b < 128U) {
      for (uint8_t t = heads[b]; t != kNoToken;
           t = entries[static_cast<size_t>(t)].next_same_first) {
        const ScratchDict::Entry& de = entries[static_cast<size_t>(t)];
        const size_t tlen = static_cast<size_t>(de.len);
        if ((i + tlen) <= n) {
          const char* const dchars = de.chars.data();
          bool match = true;
          for (size_t k = 1U; k < tlen; ++k) {
            if (s_data[i + k] != dchars[k]) {
              match = false;
              break;
            }
          }
          if (match) {
            const uint16_t tc =
                static_cast<uint16_t>(1U + static_cast<size_t>(cost[i + tlen]));
            if (tc < best_c) {
              best_c = tc;
              best_t = static_cast<int16_t>(t);
            }
          }
        }
      }
    }
    cost[i] = best_c;
    choice[i] = best_t;
  }

  uint16_t enc_bytes = cost[0];
  if (choice[0] < 0) {
    enc_bytes = static_cast<uint16_t>(static_cast<size_t>(enc_bytes) + 1U);
  }

  const bool can_use_raw = static_cast<uint8_t>(s_data[0]) < kRawBypassLimit;
  if (can_use_raw && (n <= static_cast<size_t>(enc_bytes))) {
    res.use_raw = true;
    res.encoded_bytes = static_cast<uint16_t>(n);
    return res;
  }

  res.use_raw = false;
  res.encoded_bytes = enc_bytes;
  int16_t* const step_out = res.step_tok.data();
  for (size_t i = 0U; i < n; ++i) {
    step_out[i] = choice[i];
  }
  return res;
}

// @implements REQ-STRTAB-LLR-010
inline constexpr void push_cut(std::array<size_t, kMaxCuts>& cuts,
                               size_t& cut_count, size_t pos) noexcept {
  if ((cut_count > 0U) && (cuts[cut_count - 1U] == pos)) {
    return;
  }
  if (cut_count < kMaxCuts) {
    cuts[cut_count] = pos;
    ++cut_count;
  }
}

// @implements REQ-STRTAB-LLR-010
inline constexpr size_t extract_cuts(
    std::string_view s, std::array<size_t, kMaxCuts>& cuts) noexcept {
  size_t cut_count = 0U;
  push_cut(cuts, cut_count, 0U);
  for (size_t p = 0U; p < s.size(); ++p) {
    if (s[p] == '_') {
      push_cut(cuts, cut_count, p);
      push_cut(cuts, cut_count, p + 1U);
    } else if (p > 0U) {
      const char prev = s[p - 1U];
      const char cur = s[p];
      const bool alpha_to_digit = is_ascii_alpha(prev) && is_ascii_digit(cur);
      const bool digit_to_alpha = is_ascii_digit(prev) && is_ascii_alpha(cur);
      if (alpha_to_digit || digit_to_alpha) {
        push_cut(cuts, cut_count, p);
      }
    }
  }
  push_cut(cuts, cut_count, s.size());
  return cut_count;
}

// @implements REQ-STRTAB-LLR-010
inline constexpr void record_candidate(MineScratch& scratch, size_t str_idx,
                                       size_t pos,
                                       std::string_view sub) noexcept {
  const size_t len = sub.size();
  if ((len < 2U) || (len > kMaxTokenLen) || ((pos + len) > kMaxMinePos)) {
    return;
  }
  if (static_cast<uint8_t>(sub[0]) >= 128U) {
    return;
  }

  const uint32_t h = fnv1a_32(sub);
  size_t slot = static_cast<size_t>(h & static_cast<uint32_t>(kHtSize - 1U));
  size_t idx = scratch.cand_count;
  Candidate* const cands = scratch.cands.data();
  uint16_t* const ht = scratch.ht.data();
  const char* const sub_data = sub.data();

  while (ht[slot] != 0U) {
    const size_t existing = static_cast<size_t>(ht[slot] - 1U);
    if (static_cast<size_t>(cands[existing].len) == len) {
      const char* const echars = cands[existing].chars.data();
      bool eq = true;
      for (size_t k = 0U; k < len; ++k) {
        if (echars[k] != sub_data[k]) {
          eq = false;
          break;
        }
      }
      if (eq) {
        idx = existing;
        cands[existing].freq = static_cast<uint16_t>(
            static_cast<size_t>(cands[existing].freq) + 1U);
        break;
      }
    }
    slot = (slot + 1U) & (kHtSize - 1U);
  }

  if (idx == scratch.cand_count) {
    if (scratch.cand_count >= kMaxCands) {
      return;
    }
    Candidate& dst = cands[scratch.cand_count];
    char* const dchars = dst.chars.data();
    for (size_t k = 0U; k < len; ++k) {
      dchars[k] = sub_data[k];
    }
    dst.len = static_cast<uint8_t>(len);
    dst.freq = 1U;
    dst.used = false;
    ht[slot] = static_cast<uint16_t>(scratch.cand_count + 1U);
    ++scratch.cand_count;
  }

  if (scratch.occ_count < kMaxOccs) {
    scratch.occs.data()[scratch.occ_count] = Occurrence{
        static_cast<uint16_t>(str_idx),
        static_cast<uint16_t>(idx),
        static_cast<uint8_t>(pos),
        static_cast<uint8_t>(len),
    };
    ++scratch.occ_count;
  }
}

// Strict weak ordering for Pass 3 dictionary sorting (hottest usage first, then
// longer token length first).
// @implements REQ-STRTAB-LLR-010
inline constexpr bool dict_entry_before(const ScratchDict::Entry& a,
                                        const ScratchDict::Entry& b) noexcept {
  if (a.usage != b.usage) {
    return a.usage > b.usage;
  }
  return a.len > b.len;
}

// Passes 1 & 2 of constexpr substring dictionary mining:
//   Pass 1: Structural candidate extraction + frequency >= 2 compaction.
//   Pass 2: Greedy non-overlapping cover maximizing net Flash byte savings.
// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-010
inline constexpr ScratchDict mine_dictionary(const std::string_view* names,
                                             size_t count) noexcept {
  ScratchDict dict{};
  if ((names == nullptr) || (count == 0U)) {
    rebuild_first_index(dict);
    return dict;
  }

  const size_t mine_count = (count < kMaxMineStrings) ? count : kMaxMineStrings;
  MineScratch scratch{};

  // Pass 1: collect structural substrings across underscore and alpha/digit
  // boundaries.
  for (size_t i = 0U; i < mine_count; ++i) {
    const std::string_view s = names[i];
    std::array<size_t, kMaxCuts> cuts{};
    const size_t cut_count = extract_cuts(s, cuts);
    for (size_t a = 0U; a < cut_count; ++a) {
      for (size_t b = a + 1U; (b < cut_count) && (b <= (a + 2U)); ++b) {
        const size_t start = cuts[a];
        const size_t len = cuts[b] - start;
        record_candidate(scratch, i, start, s.substr(start, len));
      }
    }
  }

  // Compact candidates to freq >= 2 and remap occurrences.
  std::array<uint16_t, kMaxCands> remap_arr{};
  Candidate* const cands = scratch.cands.data();
  Occurrence* const occs = scratch.occs.data();
  uint16_t* const remap = remap_arr.data();

  size_t active_cands = 0U;
  for (size_t c = 0U; c < scratch.cand_count; ++c) {
    if (cands[c].freq >= 2U) {
      remap[c] = static_cast<uint16_t>(active_cands + 1U);
      cands[active_cands] = cands[c];
      ++active_cands;
    }
  }
  scratch.cand_count = active_cands;

  size_t live_occs = 0U;
  for (size_t o = 0U; o < scratch.occ_count; ++o) {
    const uint16_t mapped = remap[occs[o].cand_idx];
    if (mapped != 0U) {
      Occurrence oc = occs[o];
      oc.cand_idx = static_cast<uint16_t>(mapped - 1U);
      occs[live_occs] = oc;
      ++live_occs;
    }
  }
  scratch.occ_count = live_occs;

  // Pass 2: greedy non-overlapping selection over shrinking occurrence list.
  // Each dictionary entry costs `len` bytes in dict_chars + 2 bytes in
  // dict_offsets; each non-overlapping hit saves `len - 1` bytes.
  constexpr int32_t kEntryOverheadBytes = 2;
  std::array<uint64_t, kMaxMineStrings> covered_arr{};
  std::array<uint16_t, kMaxCands> hits_arr{};
  std::array<uint16_t, kMaxCands> last_str_arr{};
  std::array<uint8_t, kMaxCands> last_end_arr{};
  uint64_t* const covered = covered_arr.data();
  uint16_t* const hits = hits_arr.data();
  uint16_t* const last_str = last_str_arr.data();
  uint8_t* const last_end = last_end_arr.data();
  ScratchDict::Entry* const dict_entries = dict.entries.data();

  while ((dict.count < kMaxTokens) && (scratch.occ_count > 0U)) {
    for (size_t c = 0U; c < scratch.cand_count; ++c) {
      hits[c] = 0U;
      last_str[c] = 0xFFFFU;
      last_end[c] = 0U;
    }

    for (size_t o = 0U; o < scratch.occ_count; ++o) {
      const Occurrence& oc = occs[o];
      const size_t c = static_cast<size_t>(oc.cand_idx);
      if ((last_str[c] == oc.str_idx) && (oc.pos < last_end[c])) {
        continue;
      }
      hits[c] = static_cast<uint16_t>(static_cast<size_t>(hits[c]) + 1U);
      last_str[c] = oc.str_idx;
      last_end[c] = static_cast<uint8_t>(static_cast<size_t>(oc.pos) +
                                         static_cast<size_t>(oc.len));
    }

    int32_t best_gain = 0;
    size_t best_c = scratch.cand_count;
    for (size_t c = 0U; c < scratch.cand_count; ++c) {
      if (cands[c].used) {
        continue;
      }
      const int32_t tlen = static_cast<int32_t>(cands[c].len);
      const int32_t net_gain = (static_cast<int32_t>(hits[c]) * (tlen - 1)) -
                               (tlen + kEntryOverheadBytes);
      if (net_gain <= 0) {
        cands[c].used = true;
      } else if (net_gain > best_gain) {
        best_gain = net_gain;
        best_c = c;
      }
    }

    if (best_c == scratch.cand_count) {
      break;
    }

    cands[best_c].used = true;
    const Candidate& ce = cands[best_c];
    ScratchDict::Entry& dst = dict_entries[dict.count];
    ++dict.count;
    for (size_t k = 0U; k < static_cast<size_t>(ce.len); ++k) {
      dst.chars.data()[k] = ce.chars.data()[k];
    }
    dst.len = ce.len;

    uint16_t prev_s = 0xFFFFU;
    uint8_t prev_e = 0U;
    for (size_t o = 0U; o < scratch.occ_count; ++o) {
      const Occurrence& oc = occs[o];
      if (static_cast<size_t>(oc.cand_idx) != best_c) {
        continue;
      }
      if ((prev_s == oc.str_idx) && (oc.pos < prev_e)) {
        continue;
      }
      const uint64_t mask =
          ((uint64_t{1U} << static_cast<uint32_t>(oc.len)) - uint64_t{1U})
          << static_cast<uint32_t>(oc.pos);
      covered[oc.str_idx] |= mask;
      prev_s = oc.str_idx;
      prev_e = static_cast<uint8_t>(static_cast<size_t>(oc.pos) +
                                    static_cast<size_t>(oc.len));
    }

    size_t next_occs = 0U;
    for (size_t o = 0U; o < scratch.occ_count; ++o) {
      const Occurrence& oc = occs[o];
      if (cands[oc.cand_idx].used) {
        continue;
      }
      const uint64_t mask =
          ((uint64_t{1U} << static_cast<uint32_t>(oc.len)) - uint64_t{1U})
          << static_cast<uint32_t>(oc.pos);
      if ((covered[oc.str_idx] & mask) == 0U) {
        occs[next_occs] = oc;
        ++next_occs;
      }
    }
    scratch.occ_count = next_occs;
  }

  rebuild_first_index(dict);
  return dict;
}

// Pass 3 of constexpr substring dictionary mining:
// exact-DP usage recount, hottest-first sort, and net-positive pruning.
// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-010
inline constexpr ScratchDict prune_dictionary(const std::string_view* names,
                                              size_t count,
                                              ScratchDict dict) noexcept {
  if ((names == nullptr) || (dict.count == 0U)) {
    return dict;
  }
  constexpr int32_t kEntryOverheadBytes = 2;
  ScratchDict::Entry* const dict_entries = dict.entries.data();
  for (size_t t = 0U; t < dict.count; ++t) {
    dict_entries[t].usage = 0U;
  }
  for (size_t i = 0U; i < count; ++i) {
    const DpResult dp = dp_encode_one(names[i], dict);
    if (dp.use_raw) {
      continue;
    }
    const int16_t* const step_tok = dp.step_tok.data();
    size_t p = 0U;
    while (p < names[i].size()) {
      const int16_t tok = step_tok[p];
      if (tok >= 0) {
        const size_t tidx = static_cast<size_t>(tok);
        dict_entries[tidx].usage = static_cast<uint16_t>(
            static_cast<size_t>(dict_entries[tidx].usage) + 1U);
        p += static_cast<size_t>(dict_entries[tidx].len);
      } else {
        ++p;
      }
    }
  }

  for (size_t a = 1U; a < dict.count; ++a) {
    const ScratchDict::Entry key = dict_entries[a];
    size_t b = a;
    while ((b > 0U) && dict_entry_before(key, dict_entries[b - 1U])) {
      dict_entries[b] = dict_entries[b - 1U];
      --b;
    }
    dict_entries[b] = key;
  }

  size_t kept = 0U;
  for (size_t t = 0U; t < dict.count; ++t) {
    const ScratchDict::Entry& e = dict_entries[t];
    const int32_t tlen = static_cast<int32_t>(e.len);
    const int32_t net = (static_cast<int32_t>(e.usage) * (tlen - 1)) -
                        (tlen + kEntryOverheadBytes);
    if (net > 0) {
      dict_entries[kept] = e;
      ++kept;
    }
  }
  dict.count = kept;
  rebuild_first_index(dict);
  return dict;
}

// Combined three-pass constexpr substring dictionary miner.
// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-010
inline constexpr ScratchDict build_dictionary(const std::string_view* names,
                                              size_t count) noexcept {
  return prune_dictionary(names, count, mine_dictionary(names, count));
}

// @implements REQ-STRTAB-LLR-009
inline constexpr size_t max_string_len(const std::string_view* names,
                                       size_t count) noexcept {
  size_t max_len = 0U;
  for (size_t i = 0U; i < count; ++i) {
    if (names[i].size() > max_len) {
      max_len = names[i].size();
    }
  }
  return max_len;
}

// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-011
inline constexpr RawMetrics measure_raw(const std::string_view* names,
                                        size_t count) noexcept {
  RawMetrics m{};
  for (size_t i = 0U; i < count; ++i) {
    m.data_bytes += names[i].size();
  }
  m.rodata_bytes = m.data_bytes + ((count + 1U) * sizeof(uint16_t));
  return m;
}

// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-011
inline constexpr ByteTokenMetrics measure_byte_token(
    const std::string_view* names, size_t count,
    const ScratchDict& dict) noexcept {
  ByteTokenMetrics m{};
  m.dict_tokens = dict.count;
  for (size_t t = 0U; t < dict.count; ++t) {
    m.dict_char_bytes += static_cast<size_t>(dict.entries[t].len);
  }
  for (size_t i = 0U; i < count; ++i) {
    const DpResult dp = dp_encode_one(names[i], dict);
    m.encoded_bytes += static_cast<size_t>(dp.encoded_bytes);
    if (dp.use_raw) {
      ++m.raw_bypass_count;
    }
  }
  m.rodata_bytes = m.dict_char_bytes +
                   ((m.dict_tokens + 1U) * sizeof(uint16_t)) + m.encoded_bytes +
                   ((count + 1U) * sizeof(uint16_t));
  return m;
}

// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-011
inline constexpr void pack_raw_into(const std::string_view* names, size_t count,
                                    uint8_t* out_data,
                                    uint16_t* out_offsets) noexcept {
  size_t pos = 0U;
  for (size_t i = 0U; i < count; ++i) {
    out_offsets[i] = static_cast<uint16_t>(pos);
    const std::string_view s = names[i];
    for (size_t k = 0U; k < s.size(); ++k) {
      out_data[pos] = static_cast<uint8_t>(s[k]);
      ++pos;
    }
  }
  out_offsets[count] = static_cast<uint16_t>(pos);
}

// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-011
inline constexpr void pack_byte_token_into(
    const std::string_view* names, size_t count, const ScratchDict& dict,
    uint8_t* out_dict_chars, uint16_t* out_dict_offsets, uint8_t* out_str_data,
    uint16_t* out_str_offsets) noexcept {
  size_t dpos = 0U;
  for (size_t t = 0U; t < dict.count; ++t) {
    out_dict_offsets[t] = static_cast<uint16_t>(dpos);
    const size_t tlen = static_cast<size_t>(dict.entries[t].len);
    for (size_t k = 0U; k < tlen; ++k) {
      out_dict_chars[dpos] = static_cast<uint8_t>(dict.entries[t].chars[k]);
      ++dpos;
    }
  }
  out_dict_offsets[dict.count] = static_cast<uint16_t>(dpos);

  size_t spos = 0U;
  for (size_t i = 0U; i < count; ++i) {
    out_str_offsets[i] = static_cast<uint16_t>(spos);
    const std::string_view s = names[i];
    const DpResult dp = dp_encode_one(s, dict);
    if (dp.use_raw) {
      for (size_t k = 0U; k < s.size(); ++k) {
        out_str_data[spos] = static_cast<uint8_t>(s[k]);
        ++spos;
      }
    } else {
      if (dp.step_tok[0] < 0) {
        out_str_data[spos] = kModePrefixByte;
        ++spos;
      }
      size_t p = 0U;
      while (p < s.size()) {
        const int16_t tok = dp.step_tok[p];
        if (tok >= 0) {
          out_str_data[spos] = static_cast<uint8_t>(
              static_cast<size_t>(kTokenBaseByte) + static_cast<size_t>(tok));
          ++spos;
          p += static_cast<size_t>(dict.entries[static_cast<size_t>(tok)].len);
        } else {
          const uint8_t b = static_cast<uint8_t>(s[p]);
          if (b >= kEscapeByte) {
            out_str_data[spos] = kEscapeByte;
            ++spos;
          }
          out_str_data[spos] = b;
          ++spos;
          ++p;
        }
      }
    }
  }
  out_str_offsets[count] = static_cast<uint16_t>(spos);
}

// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-009
inline constexpr void build_sorted_hashes_into(
    const std::string_view* names, size_t count,
    HashEntry* out_entries) noexcept {
  for (size_t i = 0U; i < count; ++i) {
    out_entries[i] = HashEntry{fnv1a_32(names[i]), static_cast<uint16_t>(i)};
  }
  constexpr std::array<size_t, 6> kGaps = {132U, 57U, 23U, 10U, 4U, 1U};
  for (const size_t gap : kGaps) {
    for (size_t a = gap; a < count; ++a) {
      const HashEntry key = out_entries[a];
      size_t b = a;
      while ((b >= gap) && (out_entries[b - gap].hash > key.hash)) {
        out_entries[b] = out_entries[b - gap];
        b -= gap;
      }
      out_entries[b] = key;
    }
  }
}

// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-009
inline constexpr bool has_no_hash_collisions(const HashEntry* sorted,
                                             size_t count) noexcept {
  for (size_t i = 1U; i < count; ++i) {
    if (sorted[i].hash == sorted[i - 1U].hash) {
      return false;
    }
  }
  return true;
}

// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-009
inline constexpr void build_lex_order_into(const std::string_view* names,
                                           size_t count,
                                           uint16_t* out_ids) noexcept {
  for (size_t i = 0U; i < count; ++i) {
    out_ids[i] = static_cast<uint16_t>(i);
  }
  constexpr std::array<size_t, 6> kGaps = {132U, 57U, 23U, 10U, 4U, 1U};
  for (const size_t gap : kGaps) {
    for (size_t a = gap; a < count; ++a) {
      const uint16_t key = out_ids[a];
      size_t b = a;
      while ((b >= gap) && (cmp_sv(names[out_ids[b - gap]], names[key]) > 0)) {
        out_ids[b] = out_ids[b - gap];
        b -= gap;
      }
      out_ids[b] = key;
    }
  }
}

// @implements REQ-STRTAB-HLR-005, REQ-STRTAB-LLR-009
inline constexpr bool has_no_duplicates(const std::string_view* names,
                                        const uint16_t* lex_order,
                                        size_t count) noexcept {
  for (size_t i = 1U; i < count; ++i) {
    if (cmp_sv(names[lex_order[i]], names[lex_order[i - 1U]]) == 0) {
      return false;
    }
  }
  return true;
}

// Selects concrete storage encoding (RawPacked or ByteToken).
// Under Encoding::Auto, selects ByteToken iff dictionary mining found at least
// one paying token AND total estimated Flash (ByteToken .rodata + Thumb-2
// decoder .text delta) is strictly smaller than RawPacked .rodata.
// @implements REQ-STRTAB-HLR-006, REQ-STRTAB-LLR-012
inline constexpr Encoding select_encoding(Encoding requested,
                                          size_t raw_rodata_bytes,
                                          size_t byte_token_rodata_bytes,
                                          size_t dict_tokens,
                                          size_t code_overhead_bytes) noexcept {
  if (requested != Encoding::Auto) {
    return requested;
  }
  const size_t byte_token_total = byte_token_rodata_bytes + code_overhead_bytes;
  if ((dict_tokens > 0U) && (byte_token_total < raw_rodata_bytes)) {
    return Encoding::ByteToken;
  }
  return Encoding::RawPacked;
}

// Selects concrete lookup index (Linear, LexBinary, or HashBinary).
// Under Lookup::Auto, selects Linear for <= kAutoLexBinaryThreshold entries and
// LexBinary for larger tables.
// @implements REQ-STRTAB-HLR-006, REQ-STRTAB-LLR-012
inline constexpr Lookup select_lookup(Lookup requested, size_t count) noexcept {
  if (requested != Lookup::Auto) {
    return requested;
  }
  return (count <= kAutoLexBinaryThreshold) ? Lookup::Linear
                                            : Lookup::LexBinary;
}

// Computes exact .rodata footprint (bytes) of the lookup index for a resolved
// Lookup mode and entry count.
// @implements REQ-STRTAB-HLR-006, REQ-STRTAB-LLR-012
inline constexpr size_t compute_index_rodata_bytes(Lookup resolved_lookup,
                                                   size_t count) noexcept {
  const size_t id_bytes = (count <= 255U) ? sizeof(uint8_t) : sizeof(uint16_t);
  if (resolved_lookup == Lookup::Linear) {
    return 0U;
  }
  if (resolved_lookup == Lookup::LexBinary) {
    return count * id_bytes;
  }
  return count * (sizeof(uint32_t) + id_bytes);
}

}  // namespace detail
}  // namespace mcu_strtab

#endif
